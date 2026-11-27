#pragma once

#include "../EmployeeWorkSystem.h"
#include <set>
#include <stdexcept>
#include <utility>

// The demo files describe already confirmed shifts and the punches recorded so far.
inline void loadAssignmentHistory(
    EmployeeWorkSystem& work,
    const std::vector<std::vector<std::string>>& assignments,
    const std::vector<std::vector<std::string>>& punches)
{
    for (const auto& row : assignments) {
        Assignment assignment(row[0], {row[4], row[5], row[6]}, row[3], row[2], row[1], "Assigned");
        work.restoreAssignedAssignment(assignment);
    }

    std::set<std::pair<std::string, std::string>> seen;
    for (const auto& row : punches) {
        const std::string& assignmentId = row[0];
        const std::string& employeeId = row[1];
        const Attendance* record = work.getAttendanceManager().findAttendance(employeeId, assignmentId);
        if (!record || !seen.emplace(assignmentId, employeeId).second)
            throw std::runtime_error("Unknown or duplicate attendance row: " + assignmentId + " / " + employeeId);
        if (!row[2].empty() && !work.recordCheckInByManager(employeeId, assignmentId, row[2]))
            throw std::runtime_error("Cannot load check-in: " + assignmentId + " / " + employeeId);
        if (!row[3].empty() && !work.recordCheckOutByManager(employeeId, assignmentId, row[3]))
            throw std::runtime_error("Cannot load check-out: " + assignmentId + " / " + employeeId);
    }
}
