#include "../ApplicationData.h"
#include <cassert>
#include <iostream>

template<class Action>
void expectDenied(Action action) {
    try {
        action();
    } catch (const std::runtime_error&) {
        return;
    }
    throw std::logic_error("Expected access to be denied");
}

int main() {
    AppData app;
    expectDenied([&] { app.deleteInvoice("HD002"); });
    expectDenied([&] { app.visibleInvoices(); });

    assert(app.login("customer01", "Customer@1234"));
    expectDenied([&] { app.getEmployees(); });
    assert(app.invoiceById("HD001"));
    assert(!app.invoiceById("HD002"));
    for (const Invoice* item : app.visibleInvoices())
        assert(item->getCustomer_id() == "KH001");
    expectDenied([&] { app.deleteInvoice("HD002"); });
    expectDenied([&] { app.getInvoices(); });
    expectDenied([&] { app.visibleAssignments(); });

    assert(app.login("driver01", "Driver@1234"));
    expectDenied([&] { app.deleteInvoice("HD002"); });
    expectDenied([&] { app.visibleInvoices(); });
    assert(!app.checkInByEmployee("NV002", "CV001"));
    assert(!app.attendanceFor("NV002", "CV001"));
    expectDenied([&] { app.removeEmployeeFromAssignment("CV001", "NV002"); });

    assert(app.login("admin", "Admin@1234"));
    const int count = app.getInvoices().getSize();
    const long long collected = app.getInvoices().calculateCollectedRevenue();
    assert(app.invoiceById("HD002"));
    assert(!app.deleteInvoice("HD001"));
    assert(app.invoiceById("HD001"));
    assert(app.getInvoices().getSize() == count);
    assert(app.deleteInvoice("HD002"));
    assert(!app.invoiceById("HD002"));
    assert(app.getInvoices().getSize() == count - 1);
    assert(app.getInvoices().calculateCollectedRevenue() == collected);

    assert(app.removeEmployeeFromAssignment("CV001", "NV002"));
    const Assignment* team = app.getAssignments().findAssignmentById("CV001");
    assert(team && !team->hasEmployee("NV002") && team->getAssignment_status() == "Planned");
    assert(app.employeeProfile("NV002"));
    assert(!app.attendanceFor("NV002", "CV001"));

    assert(!app.login("admin", "wrong"));
    expectDenied([&] { app.deleteInvoice("HD003"); });
    assert(app.login("admin", "Admin@1234"));
    app.logout();
    expectDenied([&] { app.deleteInvoice("HD003"); });
    std::cout << "PASS application session, ownership, invoice deletion and assignment removal\n";
}
