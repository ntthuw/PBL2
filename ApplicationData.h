#pragma once
#include "EmployeeWorkSystem.h"
#include "FileIO/AssignmentHistory.h"
#include "Managers/AuthManager.h"
#include "Managers/CustomerManager.h"
#include "Managers/ExpenseManager.h"
#include "Managers/InvoiceManager.h"
#include "Policies/FeePolicy.h"
#include "Objects/Driver.h"
#include "Objects/Janitor.h"
#include "Objects/Manager.h"
#include <cerrno>
#include <memory>
#include <map>
#include <functional>
#include <ctime>
#include <fstream>
#include <iomanip>
#include <sstream>
#include <stdexcept>
#include <string>
#include <vector>

using namespace std;

class AppData {
    struct Records {
        EmployeeManager employees;
        AssignmentManager assignments;
        AttendanceManager attendance;
        VehicleManager vehicles;
        EmployeeWorkSystem work;
        CustomerManager customers;
        InvoiceManager invoices;
        ExpenseManager expenses;
        unique_ptr<FeePolicy> fees;
        Records() : work(employees, assignments, attendance, vehicles) {}
    };
    AuthManager auth;
    unique_ptr<Records> current;
    unique_ptr<Records> editedManagerRecords;
    bool managerEdited = false;
    map<pair<string,string>, Attendance> punches;

public:
    AppData() { auth.loadFromFile("data/demo_users.txt"); }

private:
    vector<vector<string> > readRows(const string& path, size_t columns, bool optional = false,
        const function<bool(const vector<string>&)>& include = {})
    {
        ifstream file(path.c_str());
        if (!file.is_open() && optional && errno == ENOENT) return {};
        if (!file.is_open()) throw runtime_error("Không mở được " + path);
        vector<vector<string> > rows;
        string line;
        while (getline(file, line)) {
            if (!line.empty() && line[line.size() - 1] == '\r') line.erase(line.size() - 1);
            if (line.empty() || line[0] == '#') continue;
            vector<string> fields;
            string field;
            stringstream stream(line);
            while (getline(stream, field, '|')) fields.push_back(field);
            if (!line.empty() && line[line.size() - 1] == '|') fields.push_back("");
            if (!fields.empty() && (fields[0] == "EmployeeID" || fields[0] == "VehicleID" || fields[0] == "AssignmentID")) continue;
            if (include && !include(fields)) continue;
            if (fields.size() != columns) throw runtime_error(path + ": cột dữ liệu không hợp lệ");
            rows.push_back(fields);
        }
        return rows;
    }

    void loadEmployees(const string& path, const string& owner = "")
    {
        vector<vector<string> > rows = readRows(path, 5, false, [&](const vector<string>& row) { return owner.empty() || (!row.empty() && row[0] == owner); });
        for (size_t i = 0; i < rows.size(); ++i) {
            Employee* employee = nullptr;
            if (rows[i][3] == "Driver") employee = new Driver(rows[i][0], rows[i][1], rows[i][2]);
            else if (rows[i][3] == "Janitor") employee = new Janitor(rows[i][0], rows[i][1], rows[i][2]);
            else if (rows[i][3] == "Manager") employee = new Manager(rows[i][0], rows[i][1], rows[i][2]);
            else throw runtime_error("Chức vụ không hợp lệ: " + rows[i][3]);
            try {
                employee->set_status(rows[i][4]);
                current->work.addEmployee(*employee);
            } catch (...) {
                delete employee;
                throw;
            }
            delete employee;
        }
    }

    void loadVehicles(const string& path)
    {
        vector<vector<string> > rows = readRows(path, 4);
        for (size_t i = 0; i < rows.size(); ++i) {
            Vehicle vehicle(rows[i][0], rows[i][1], stod(rows[i][2]), stod(rows[i][3]));
            current->vehicles.addVehicle(vehicle);
        }
        current->work.syncVehicleStatuses();
    }

    void loadAssignments(const string& path)
    {
        vector<vector<string> > rows = readRows(path, 7);
        for (size_t i = 0; i < rows.size(); ++i) {
            Assignment assignment(rows[i][0], vector<string>(), "", rows[i][2], resolveDate(rows[i][1]), "Planned");
            current->work.createAssignment(assignment);
            for (int member = 4; member <= 6; ++member) {
                if (!current->work.addEmployeeToAssignment(rows[i][0], rows[i][member]))
                    throw runtime_error("Không tạo được nhóm cho " + rows[i][0]);
            }
            if (!current->work.assignVehicle(rows[i][0], rows[i][3]) || !current->work.confirmAssignment(rows[i][0]))
                throw runtime_error("Không xác nhận được " + rows[i][0]);
        }
        current->work.syncVehicleStatuses();
    }

    void loadCustomers(const string& path, const string& owner = "")
    {
        vector<vector<string> > rows = readRows(path, 6, false, [&](const vector<string>& row) { return owner.empty() || (!row.empty() && row[0] == owner); });
        for (size_t i = 0; i < rows.size(); ++i) {
            Customer customer(rows[i][0], rows[i][1], rows[i][2], rows[i][3], rows[i][4], rows[i][5]);
            customer.validate();
            if (current->fees) (void)current->fees->getFee(customer.getCustomer_type(), customer.getService_area());
            current->customers.addCustomer(customer);
        }
    }

    void checkInvoiceRelations() const
    {
        for (int i = 0; i < current->invoices.getSize(); ++i)
            if (!current->customers.findCustomerById(current->invoices[i].getCustomer_id()))
                throw runtime_error("Hóa đơn có mã khách hàng không tồn tại");
    }

    void require(Permission permission) const {
        if (!auth.hasPermission(permission)) throw runtime_error("Tài khoản không có quyền thực hiện thao tác này");
    }

    void loadManager() {
        require(Permission::ManageEmployees);
        loadEmployees("data/employee.txt");
        require(Permission::ManageVehicles);
        loadVehicles("data/vehicle.txt");
        require(Permission::ManageAssignments);
        loadAssignments("data/assignment.txt");
        require(Permission::ViewAllAttendance);
        loadAssignmentHistory(current->work, readRows("data/assignment_history.txt", 7, true),
                              readRows("data/attendance.txt", 4, true));
        require(Permission::ManageCustomers);
        current->fees.reset(new FeePolicy("data/fee.txt"));
        loadCustomers("data/customer.txt");
        require(Permission::ManageInvoices);
        current->invoices.loadFromFile("data/invoice.txt");
        checkInvoiceRelations();
        require(Permission::ManageExpenses);
        current->expenses.loadFromFile("data/expenses.txt");
    }

    void loadCustomerSession(const string& id) {
        require(Permission::ViewOwnInvoices);
        if (editedManagerRecords) {
            const auto& source = *editedManagerRecords;
            const Customer* profile = source.customers.findCustomerById(id);
            if (profile) current->customers.addCustomer(*profile);
            for (int i = 0; i < source.invoices.getSize(); ++i)
                if (source.invoices[i].getCustomer_id() == id) current->invoices.addInvoice(source.invoices[i]);
        } else {
            loadCustomers("data/customer.txt", id);
            current->invoices.loadFromFile("data/invoice.txt", id);
        }
    }

    void loadEmployeeSession(const string& id) {
        require(Permission::ViewOwnWork);
        require(Permission::ViewOwnAttendance);
        if (editedManagerRecords) {
            const auto& source = *editedManagerRecords;
            const Employee* profile = source.employees.findEmployeeById(id);
            if (profile) current->employees.addEmployee(*profile);
            for (int i = 0; i < source.assignments.getSize(); ++i)
                if (source.assignments[i].hasEmployee(id)) current->assignments.addAssignment(source.assignments[i]);
            for (int i = 0; i < source.attendance.getSize(); ++i)
                if (source.attendance[i].getEmployee_id() == id) current->attendance.addAttendance(source.attendance[i]);
        } else {
            loadEmployees("data/employee.txt", id);
            for (const string path : {"data/assignment.txt", "data/assignment_history.txt"}) {
                const auto shifts = readRows(path, 7, path == "data/assignment_history.txt", [&](const vector<string>& row) {
                    return row.size() >= 7 && (row[4] == id || row[5] == id || row[6] == id);
                });
                for (const auto& row : shifts) {
                    string date = resolveDate(row[1]);
                    current->assignments.addAssignment(Assignment(row[0], {row[4],row[5],row[6]}, row[3], row[2], date, "Assigned"));
                    current->attendance.addAttendance(Attendance(row[0], id, row[0], date, "", "", "Pending"));
                }
            }
            auto ownPunches = readRows("data/attendance.txt", 4, true, [&](const vector<string>& row) {
                return row.size() > 1 && row[1] == id;
            });
            loadAssignmentHistory(current->work, {}, ownPunches);
        }
    }

    void restorePunches() {
        for (int i = 0; i < current->attendance.getSize(); ++i) {
            Attendance& item = current->attendance[i];
            auto saved = punches.find({item.getEmployee_id(), item.getAssignment_id()});
            if (saved != punches.end()) {
                item.setCheck_in(saved->second.getCheck_in());
                item.setCheck_out(saved->second.getCheck_out());
                item.setAttendance_status(saved->second.getAttendance_status());
            }
        }
    }

public:
    string resolveDate(const string& value)
    {
        if (value.compare(0, 6, "TODAY+") != 0) return value;
        const int offset = stoi(value.substr(6));
        time_t now = time(nullptr);
        tm date = {};
#ifdef _WIN32
        localtime_s(&date, &now);
#else
        tm* local = localtime(&now);
        if (!local) throw runtime_error("Không đọc được ngày hiện tại");
        date = *local;
#endif
        date.tm_hour = 12;
        date.tm_mday += offset;
        date.tm_isdst = -1;
        mktime(&date);
        ostringstream out;
        out << setfill('0') << setw(4) << date.tm_year + 1900 << '-'
            << setw(2) << date.tm_mon + 1 << '-' << setw(2) << date.tm_mday;
        return out.str();
    }

    const EmployeeManager& getEmployees() const {
        require(Permission::ManageEmployees);
        return current->employees;
    }

    const VehicleManager& getVehicles() const {
        require(Permission::ManageVehicles);
        return current->vehicles;
    }

    const CustomerManager& getCustomers() const {
        require(Permission::ManageCustomers);
        return current->customers;
    }

    const InvoiceManager& getInvoices() const {
        require(Permission::ManageInvoices);
        return current->invoices;
    }

    const ExpenseManager& getExpenses() const {
        require(Permission::ManageExpenses);
        return current->expenses;
    }

    const AssignmentManager& getAssignments() const {
        require(Permission::ManageAssignments);
        return current->assignments;
    }

    const AttendanceManager& getAttendance() const {
        require(Permission::ViewAllAttendance);
        return current->attendance;
    }

    void addEmployee(const Employee& employee) {
        require(Permission::ManageEmployees);
        managerEdited = true;
        current->work.addEmployee(employee);
    }

    bool editEmployee(const string& id, const Employee& employee) {
        require(Permission::ManageEmployees);
        managerEdited = true;
        return current->work.editEmployee(id, employee);
    }

    bool deleteEmployee(const string& id) {
        require(Permission::ManageEmployees);
        managerEdited = true;
        return current->work.deleteEmployee(id);
    }

    bool editAssignment(const string& id, const Assignment& item) {
        require(Permission::ManageAssignments);
        managerEdited = true;
        return current->work.editAssignment(id, item);
    }

    void createAssignment(const Assignment& item) {
        require(Permission::ManageAssignments);
        managerEdited = true;
        current->work.createAssignment(item);
    }

    bool addEmployeeToAssignment(const string& id, const string& member) {
        require(Permission::ManageAssignments);
        managerEdited = true;
        return current->work.addEmployeeToAssignment(id, member);
    }

    bool removeEmployeeFromAssignment(const string& id, const string& member) {
        require(Permission::ManageAssignments);
        managerEdited = true;
        return current->work.removeEmployeeFromAssignment(id, member);
    }

    bool assignVehicle(const string& id, const string& vehicle) {
        require(Permission::ManageAssignments);
        managerEdited = true;
        return current->work.assignVehicle(id, vehicle);
    }

    bool confirmAssignment(const string& id) {
        require(Permission::ManageAssignments);
        managerEdited = true;
        return current->work.confirmAssignment(id);
    }

    bool cancelAssignment(const string& id) {
        require(Permission::ManageAssignments);
        managerEdited = true;
        return current->work.cancelAssignment(id);
    }

    bool completeAssignment(const string& id) {
        require(Permission::ManageAssignments);
        managerEdited = true;
        return current->work.completeAssignment(id);
    }

    bool deleteAssignment(const string& id) {
        require(Permission::ManageAssignments);
        managerEdited = true;
        return current->work.deleteAssignment(id);
    }

    bool recordCheckInByManager(const string& employee, const string& id, const string& time) {
        require(Permission::CorrectAttendance);
        managerEdited = true;
        return current->work.recordCheckInByManager(employee, id, time);
    }

    bool correctCheckInByManager(const string& employee, const string& id, const string& time) {
        require(Permission::CorrectAttendance);
        managerEdited = true;
        return current->work.correctCheckInByManager(employee, id, time);
    }

    bool recordCheckOutByManager(const string& employee, const string& id, const string& time) {
        require(Permission::CorrectAttendance);
        managerEdited = true;
        return current->work.recordCheckOutByManager(employee, id, time);
    }

    bool correctCheckOutByManager(const string& employee, const string& id, const string& time) {
        require(Permission::CorrectAttendance);
        managerEdited = true;
        return current->work.correctCheckOutByManager(employee, id, time);
    }

    bool deleteVehicle(const string& id) {
        require(Permission::ManageVehicles);
        managerEdited = true;
        return current->work.deleteVehicle(id);
    }

    void syncVehicleStatuses() {
        require(Permission::ManageVehicles);
        managerEdited = true;
        current->work.syncVehicleStatuses();
    }

    void addVehicle(const Vehicle& item) {
        require(Permission::ManageVehicles);
        managerEdited = true;
        current->vehicles.addVehicle(item);
    }

    bool editVehicle(const string& id, const Vehicle& item) {
        require(Permission::ManageVehicles);
        managerEdited = true;
        return current->vehicles.editVehicle(id, item);
    }

    void addCustomer(const Customer& item) {
        require(Permission::ManageCustomers);
        managerEdited = true;
        current->customers.addCustomer(item);
    }

    bool editCustomer(const string& id, const Customer& item) {
        require(Permission::ManageCustomers);
        managerEdited = true;
        if (current->invoices.hasInvoicesForCustomer(id)) return false;
        return current->customers.editCustomer(id, item);
    }

    bool deleteCustomer(const string& id) {
        require(Permission::ManageCustomers);
        managerEdited = true;
        if (current->invoices.hasInvoicesForCustomer(id)) return false;
        return current->customers.deleteCustomer(id);
    }

    void addExpense(const Expense& item) {
        require(Permission::ManageExpenses);
        managerEdited = true;
        current->expenses.addExpense(item);
    }

    bool editExpense(const string& id, const Expense& item) {
        require(Permission::ManageExpenses);
        managerEdited = true;
        return current->expenses.editExpense(id, item);
    }

    bool deleteExpense(const string& id) {
        require(Permission::ManageExpenses);
        managerEdited = true;
        return current->expenses.deleteExpense(id);
    }

    void addInvoice(const Invoice& item) {
        require(Permission::ManageInvoices);
        managerEdited = true;
        current->invoices.addInvoice(item);
    }

    bool deleteInvoice(const string& id) {
        require(Permission::ManageInvoices);
        managerEdited = true;
        return current->invoices.deleteInvoice(id);
    }

    bool markAsPaid(const string& id) {
        require(Permission::ManageInvoices);
        managerEdited = true;
        return current->invoices.markAsPaid(id);
    }

    bool checkInByEmployee(const string& employee, const string& assignment) {
        if (!auth.canAccess(Permission::CheckInSelf, employee)) return false;
        if (!current->work.checkInByEmployee(employee, assignment)) return false;
        punches[{employee, assignment}] = *current->attendance.findAttendance(employee, assignment);
        return true;
    }

    bool checkOutByEmployee(const string& employee, const string& assignment) {
        if (!auth.canAccess(Permission::CheckOutSelf, employee)) return false;
        if (!current->work.checkOutByEmployee(employee, assignment)) return false;
        punches[{employee, assignment}] = *current->attendance.findAttendance(employee, assignment);
        return true;
    }


    const AuthManager& session() const { return auth; }
    bool login(const string& name, const string& password) {
        logout();
        if (!auth.login(name, password)) return false;
        try {
            const User& user = *auth.getCurrentUser();
            require(Permission::ViewDashboard);
            current.reset(new Records());
            switch (user.getRole()) {
                case UserRole::Manager:
                    if (editedManagerRecords) {
                        current = std::move(editedManagerRecords);
                        managerEdited = true;
                    } else loadManager();
                    restorePunches();
                    if (!punches.empty()) managerEdited = true;
                    punches.clear();
                    break;
                case UserRole::Employee:
                    loadEmployeeSession(user.getLinkedId());
                    restorePunches();
                    break;
                case UserRole::Customer:
                    loadCustomerSession(user.getLinkedId());
                    break;
            }
            return true;
        } catch (...) {
            logout();
            throw;
        }
    }

    void logout() {
        if (managerEdited) editedManagerRecords = std::move(current);
        current.reset();
        managerEdited = false;
        auth.logout();
    }
    void addUser(const User& user) { auth.addUser(user); }
    bool disableUser(const string& id) { return auth.disableUser(id); }
    const FeePolicy& feePolicy() const { require(Permission::ManageCustomers); return *current->fees; }
    const Employee* employeeProfile(const string& id) const {
        return auth.canAccess(Permission::ViewOwnWork, id) ? current->employees.findEmployeeById(id) : nullptr;
    }
    const Customer* customerProfile(const string& id) const {
        return auth.canAccess(Permission::ViewOwnInvoices, id) ? current->customers.findCustomerById(id) : nullptr;
    }
    const Attendance* attendanceFor(const string& id, const string& assignment) const {
        return auth.canAccess(Permission::ViewOwnAttendance, id) ? current->attendance.findAttendance(id, assignment) : nullptr;
    }
    const Invoice* invoiceById(const string& id) const {
        require(Permission::ViewOwnInvoices);
        const Invoice* item = current->invoices.findInvoiceById(id);
        return item && auth.canAccess(Permission::ViewOwnInvoices, item->getCustomer_id()) ? item : nullptr;
    }

    vector<const Invoice*> visibleInvoices() const {
        require(Permission::ViewOwnInvoices);
        vector<const Invoice*> result;
        for (int i = 0; i < current->invoices.getSize(); ++i)
            if (auth.canAccess(Permission::ViewOwnInvoices, current->invoices[i].getCustomer_id())) result.push_back(&current->invoices[i]);
        return result;
    }

    vector<const Attendance*> visibleAttendance() const {
        require(Permission::ViewOwnAttendance);
        vector<const Attendance*> result;
        for (int i = 0; i < current->attendance.getSize(); ++i)
            if (auth.canAccess(Permission::ViewOwnAttendance, current->attendance[i].getEmployee_id())) result.push_back(&current->attendance[i]);
        return result;
    }

    vector<const Assignment*> visibleAssignments() const {
        require(Permission::ViewOwnWork);
        vector<const Assignment*> result;
        for (int i = 0; i < current->assignments.getSize(); ++i)
            if (auth.hasPermission(Permission::ManageAssignments) || current->assignments[i].hasEmployee(auth.getCurrentUser()->getLinkedId())) result.push_back(&current->assignments[i]);
        return result;
    }

};
