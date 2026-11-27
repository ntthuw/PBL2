#include "../FileIO/AssignmentHistory.h"
#include "../Objects/Driver.h"
#include "../Objects/Janitor.h"

#include <ctime>
#include <iostream>
#include <stdexcept>

namespace {
    void require(bool passed, const string& message) {
        if (!passed) throw runtime_error(message);
    }
}

int main() {
    try {
        EmployeeManager employees;
        AssignmentManager assignments;
        AttendanceManager attendance;
        VehicleManager vehicles;
        EmployeeWorkSystem work(employees, assignments, attendance, vehicles);
        work.addEmployee(Driver("NV001", "An", "Da Nang"));
        work.addEmployee(Janitor("NV002", "Binh", "Da Nang"));
        work.addEmployee(Janitor("NV003", "Cuong", "Da Nang"));
        vehicles.addVehicle(Vehicle("XE001", "Available", 5, 0));

        const vector<string> team = {"NV001", "NV002", "NV003"};
        const time_t now = time(nullptr);
        const int year = localtime(&now)->tm_year + 1900;
        const string pastDate = to_string(year - 1) + "-01-01";
        const string futureDate = to_string(year + 1) + "-01-01";

        bool pastCreationRejected = false;
        try {
            work.createAssignment(Assignment("CV007", team, "XE001", "CA01", pastDate, "Planned"));
        } catch (const invalid_argument&) {
            pastCreationRejected = true;
        }
        require(pastCreationRejected, "Created a new shift in the past");
        loadAssignmentHistory(work,
            {{"CV007", pastDate, "CA01", "XE001", "NV001", "NV002", "NV003"}},
            {{"CV007", "NV001", "05:30", "12:00"},
             {"CV007", "NV002", "05:40", ""},
             {"CV007", "NV003", "", ""}});
        require(attendance.getSize() == 3, "Expected an attendance record for each team member");
        require(work.completeAssignment("CV007"), "Could not complete the ended shift");
        require(assignments[0].getAssignment_status() == "Completed", "Expected Completed");
        require(!work.completeAssignment("CV007"), "Completed the same shift twice");

        const Attendance* driver = attendance.findAttendance("NV001", "CV007");
        const Attendance* missing = attendance.findAttendance("NV002", "CV007");
        const Attendance* absent = attendance.findAttendance("NV003", "CV007");
        require(driver && driver->getAttendance_status() == "OnTime" &&
                driver->getCheck_in() == "05:30" && driver->getCheck_out() == "12:00",
                "Expected OnTime with both recorded times");
        require(missing && missing->getAttendance_status() == "MissingCheckOut" &&
                missing->getCheck_in() == "05:40" && missing->getCheck_out().empty(),
                "Expected MissingCheckOut with the original check-in");
        require(absent && absent->getAttendance_status() == "Absent" &&
                absent->getCheck_in().empty() && absent->getCheck_out().empty(),
                "Expected Absent with no recorded times");

        work.createAssignment(Assignment("CV001", team, "XE001", "CA01", futureDate, "Planned"));
        require(work.confirmAssignment("CV001"), "Could not confirm the future shift");
        require(!work.completeAssignment("CV001"), "Completed a future shift");
        require(assignments[1].getAssignment_status() == "Assigned", "Future shift changed status");
        for (const string& employeeId : team) {
            const Attendance* record = attendance.findAttendance(employeeId, "CV001");
            require(record && record->getAttendance_status() == "Pending", "Future attendance changed");
        }
        cout << "PASS: complete assignment and finalize attendance\n";
        return 0;
    } catch (const exception& error) {
        cerr << "TEST FAILED: " << error.what() << '\n';
        return 1;
    }
}
