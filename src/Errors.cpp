// SPDX-License-Identifier: MIT
#include "iplusplusdme/Errors.hpp"

#include <cstddef>

namespace iplusplusdme {

namespace {
// Table mirrors spec v1.7 Section 8.2 verbatim.
// IMPORTANT: text strings must match the spec exactly - the client may
// rely on them.
constexpr ErrorEntry kTable[] = {
    // Protocol / syntax
    {error_codes::BufferFull,               Severity::Info,    "Buffer full"},
    {error_codes::IllegalTag,               Severity::Error,   "Illegal tag"},
    {error_codes::NoSpaceAtPos6,            Severity::Error,   "No space at pos. 6"},
    {error_codes::Reserved0003,             Severity::Error,   "Reserved"},
    {error_codes::Reserved0004,             Severity::Error,   "Reserved"},
    {error_codes::Reserved0005,             Severity::Error,   "Reserved"},
    {error_codes::TransactionAborted,       Severity::Error,   "Transaction aborted (Use ClearAllErrors To Continue)"},
    {error_codes::IllegalCharacter,         Severity::UserErr, "Illegal character"},
    {error_codes::ProtocolError,            Severity::UserErr, "Protocol error"},

    // DME
    {error_codes::EmergencyStop,            Severity::UserErr, "Emergency stop"},
    {error_codes::UnsupportedCommand,       Severity::UserErr, "Unsupported command"},
    {error_codes::IncorrectArguments,       Severity::UserErr, "Incorrect arguments"},
    {error_codes::ControllerCommFailure,    Severity::Fatal,   "Controller communications failure"},
    {error_codes::ArgumentOutOfRange,       Severity::Warning, "Argument out of range"},
    {error_codes::ArgumentNotRecognized,    Severity::UserErr, "Argument not recognized"},
    {error_codes::ArgumentNotSupported,     Severity::UserErr, "Argument not supported"},
    {error_codes::IllegalCommand,           Severity::UserErr, "Illegal command"},
    {error_codes::BadContext,               Severity::UserErr, "Bad context"},
    {error_codes::BadArgument,              Severity::UserErr, "Bad argument"},
    {error_codes::BadProperty,              Severity::UserErr, "Bad property"},
    {error_codes::ErrorProcessingMethod,    Severity::UserErr, "Error processing method"},
    {error_codes::NoDaemonsActive,          Severity::Warning, "No daemons are active"},
    {error_codes::DaemonDoesNotExist,       Severity::Error,   "Daemon does not exist"},
    {error_codes::UseClearAllErrorsToCont,  Severity::Error,   "Use ClearAllErrors to continue"},
    {error_codes::DaemonAlreadyExists,      Severity::Error,   "Daemon already exists"},

    // CartCMM
    {error_codes::MachineInErrorState,      Severity::UserErr, "Machine in error state"},
    {error_codes::IllegalTouch,             Severity::Error,   "Illegal touch"},
    {error_codes::AxisDoesNotExist,         Severity::Fatal,   "Axis does not exist"},
    {error_codes::NoTouch,                  Severity::Error,   "No touch"},
    {error_codes::NumAnglesNotSupported,    Severity::Fatal,   "Number of angles not supported on current device"},
    {error_codes::ErrorDuringHome,          Severity::UserErr, "Error during home"},
    {error_codes::SurfaceNotFound,          Severity::Error,   "Surface not found"},
    {error_codes::ThetaOutOfRange,          Severity::UserErr, "Theta out of range"},
    {error_codes::TargetOutOfMachineVolume, Severity::UserErr, "Target position out of machine volume"},
    {error_codes::AirPressureOutOfRange,    Severity::UserErr, "Air pressure out of range"},
    {error_codes::VectorHasNoNorm,          Severity::Error,   "Vector has no norm"},
    {error_codes::UnableToMove,             Severity::Error,   "Unable to move"},
    {error_codes::BadLockCombinations,      Severity::Error,   "Bad lock combinations"},
    {error_codes::CoordSystemNotFound,      Severity::UserErr, "Coordinate system not found"},

    // ToolChanger
    {error_codes::FailedToReseatHead,       Severity::UserErr, "Failed to re-seat head"},
    {error_codes::ProbeNotArmed,            Severity::UserErr, "Probe not armed"},
    {error_codes::ToolNotFound,             Severity::UserErr, "Tool not found"},
    {error_codes::ToolNotDefined,           Severity::UserErr, "Tool not defined"},
    {error_codes::CollectionNotFound,       Severity::UserErr, "Collection not found"},
    {error_codes::ToolNotAlignable,         Severity::Error,   "Tool not alignable"},
    {error_codes::ToolPropertyNotApplicable,Severity::Warning, "Tool property not applicable"},
    {error_codes::ToolNotAlignableToOrient, Severity::UserErr, "Tool not alignable to given orientation"},

    // Tool
    {error_codes::ToolNotCalibrated,        Severity::UserErr, "Tool not calibrated"},
    {error_codes::HeadErrorExcessiveForce,  Severity::Error,   "Head error excessive force"},
    {error_codes::ProbeTypeDisallows,       Severity::UserErr, "Type of probe does not allow this operation"},
};
// NOTE: Axis range entries (2500-2506) follow; we keep them in a second
// array to keep std::array<>'s size auto-deduction simple.

constexpr ErrorEntry kAxisTable[] = {
    {error_codes::MachineLimitEncountered,  Severity::UserErr, "Machine limit encountered (Move Out Of Limits)"},
    {error_codes::AxisNotActive,            Severity::UserErr, "Axis not active"},
    {error_codes::AxisPositionError,        Severity::UserErr, "Axis position error"},
    {error_codes::ScaleReadHeadFailure,     Severity::Fatal,   "Scale read head failure"},
    {error_codes::Collision,                Severity::UserErr, "Collision"},
    {error_codes::SpecifiedAngleOutOfRange, Severity::Error,   "Specified angle out of range"},
    {error_codes::PartNotAligned,           Severity::Error,   "Part not aligned"},
};

const ErrorEntry* lookup(std::uint16_t code) {
    for (const auto& e : kTable)     if (e.code == code) return &e;
    for (const auto& e : kAxisTable) if (e.code == code) return &e;
    return nullptr;
}
} // namespace

const ErrorEntry* findError(std::uint16_t code) { return lookup(code); }

std::string_view errorText(std::uint16_t code) {
    if (const auto* e = lookup(code)) return e->text;
    return {};
}

Severity defaultSeverity(std::uint16_t code) {
    if (const auto* e = lookup(code)) return e->defaultSeverity;
    return Severity::Error; // safe default for unknown / vendor codes
}

} // namespace iplusplusdme
