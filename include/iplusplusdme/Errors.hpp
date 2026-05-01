// SPDX-License-Identifier: MIT
// I++ DME Error definitions
// Reference: I++ DME Specification v1.7, Section 8 (Error Handling)
#pragma once

#include <cstdint>
#include <string>
#include <string_view>

namespace iplusplusdme {

// -----------------------------------------------------------------------------
// Severity (F1, spec 8.1)
// -----------------------------------------------------------------------------
//   0 : Info
//   1 : Warning  (severity 0..1 do NOT interfere with pending commands)
//   2 : Error, client should be able to repair
//   3 : Error, user interaction necessary
//   9 : Fatal server error
//
//  Only severity >= 2 requires ClearAllErrors() before further processing.
enum class Severity : std::uint8_t {
    Info     = 0,
    Warning  = 1,
    Error    = 2,
    UserErr  = 3,
    Fatal    = 9,
};

[[nodiscard]] inline bool requiresClear(Severity s) {
    return static_cast<std::uint8_t>(s) >= 2;
}

// -----------------------------------------------------------------------------
// Error number ranges (spec 8.2)
// -----------------------------------------------------------------------------
//   0000-0499  Protocol / syntax errors
//   0500-0999  DME execution errors
//   1000-1499  CartCMM execution errors
//   1500-1999  ToolChanger errors
//   2000-2499  Tool errors
//   2500-2999  Axis errors
//   5000-5999  reserved (OSIS - optical systems)
//   5000-7999  reserved
//   8000-8999  server-definable
//   9000-9999  client-definable

// -----------------------------------------------------------------------------
// Predefined error codes (spec 8.2 table). The values below match the
// "Error No." column of the table verbatim. The default severity is the
// "Default severity class" column; the server is allowed to adapt severity
// per spec 8.1 remarks.
// -----------------------------------------------------------------------------
struct ErrorEntry {
    std::uint16_t code;
    Severity      defaultSeverity;
    const char*   text;     // exactly as in spec 8.2
};

namespace error_codes {
// Protocol / syntax (0000 - 0499)
inline constexpr std::uint16_t BufferFull               = 0;
inline constexpr std::uint16_t IllegalTag               = 1;
inline constexpr std::uint16_t NoSpaceAtPos6            = 2;
inline constexpr std::uint16_t Reserved0003             = 3;
inline constexpr std::uint16_t Reserved0004             = 4;
inline constexpr std::uint16_t Reserved0005             = 5;
inline constexpr std::uint16_t TransactionAborted       = 6;
inline constexpr std::uint16_t IllegalCharacter         = 7;
inline constexpr std::uint16_t ProtocolError            = 8;

// DME (0500 - 0999)
inline constexpr std::uint16_t EmergencyStop            = 500;
inline constexpr std::uint16_t UnsupportedCommand       = 501;
inline constexpr std::uint16_t IncorrectArguments       = 502;
inline constexpr std::uint16_t ControllerCommFailure    = 503;
inline constexpr std::uint16_t ArgumentOutOfRange       = 504;
inline constexpr std::uint16_t ArgumentNotRecognized    = 505;
inline constexpr std::uint16_t ArgumentNotSupported     = 506;
inline constexpr std::uint16_t IllegalCommand           = 507;
inline constexpr std::uint16_t BadContext               = 508;
inline constexpr std::uint16_t BadArgument              = 509; // spec 1.4.1: "Bad argument"
inline constexpr std::uint16_t BadProperty              = 510;
inline constexpr std::uint16_t ErrorProcessingMethod    = 511;
inline constexpr std::uint16_t NoDaemonsActive          = 512;
inline constexpr std::uint16_t DaemonDoesNotExist       = 513;
inline constexpr std::uint16_t UseClearAllErrorsToCont  = 514;
inline constexpr std::uint16_t DaemonAlreadyExists      = 515;

// CartCMM (1000 - 1499)
inline constexpr std::uint16_t MachineInErrorState      = 1000;
inline constexpr std::uint16_t IllegalTouch             = 1001;
inline constexpr std::uint16_t AxisDoesNotExist         = 1002;
inline constexpr std::uint16_t NoTouch                  = 1003;
inline constexpr std::uint16_t NumAnglesNotSupported    = 1004;
inline constexpr std::uint16_t ErrorDuringHome          = 1005;
inline constexpr std::uint16_t SurfaceNotFound          = 1006;
inline constexpr std::uint16_t ThetaOutOfRange          = 1007;
inline constexpr std::uint16_t TargetOutOfMachineVolume = 1008;
inline constexpr std::uint16_t AirPressureOutOfRange    = 1009;
inline constexpr std::uint16_t VectorHasNoNorm          = 1010; // added v1.4
inline constexpr std::uint16_t UnableToMove             = 1011; // added v1.4
inline constexpr std::uint16_t BadLockCombinations      = 1012;
inline constexpr std::uint16_t CoordSystemNotFound      = 1013;

// ToolChanger (1500 - 1999)
inline constexpr std::uint16_t FailedToReseatHead       = 1500;
inline constexpr std::uint16_t ProbeNotArmed            = 1501;
inline constexpr std::uint16_t ToolNotFound             = 1502;
inline constexpr std::uint16_t ToolNotDefined           = 1503;
inline constexpr std::uint16_t CollectionNotFound       = 1504;
inline constexpr std::uint16_t ToolNotAlignable         = 1505;
inline constexpr std::uint16_t ToolPropertyNotApplicable= 1506; // v1.7
inline constexpr std::uint16_t ToolNotAlignableToOrient = 1507; // v1.7

// Tool (2000 - 2499)
inline constexpr std::uint16_t ToolNotCalibrated        = 2000;
inline constexpr std::uint16_t HeadErrorExcessiveForce  = 2001;
inline constexpr std::uint16_t ProbeTypeDisallows       = 2002;

// Axis (2500 - 2999)
inline constexpr std::uint16_t MachineLimitEncountered  = 2500;
inline constexpr std::uint16_t AxisNotActive            = 2501;
inline constexpr std::uint16_t AxisPositionError        = 2502;
inline constexpr std::uint16_t ScaleReadHeadFailure     = 2503;
inline constexpr std::uint16_t Collision                = 2504;
inline constexpr std::uint16_t SpecifiedAngleOutOfRange = 2505;
inline constexpr std::uint16_t PartNotAligned           = 2506;
} // namespace error_codes

/// Returns the predefined entry for `code`, or nullptr if `code` is not in the
/// table (including reserved / vendor / client ranges).
[[nodiscard]] const ErrorEntry* findError(std::uint16_t code);

/// Returns the canonical text for `code` per spec 8.2, or empty string view if
/// the code is outside the predefined table.
[[nodiscard]] std::string_view errorText(std::uint16_t code);

/// Returns the default severity per spec 8.2, or Severity::Error if unknown.
[[nodiscard]] Severity defaultSeverity(std::uint16_t code);

// -----------------------------------------------------------------------------
// Error response payload (spec 6.1.4.2 ErrorResponse / 8.1 fields)
//   Tag ! Error(F1, F2, F3, Text)
//      F1 : severity number (single digit) - we store as Severity enum
//      F2 : error number   (4 digits)
//      F3 : method name (no whitespace, NOT quoted)
//      Text : double-quoted text string
// -----------------------------------------------------------------------------
struct ErrorInfo {
    Severity      severity;     // F1
    std::uint16_t code;         // F2
    std::string   method;       // F3 (e.g. "GoTo")
    std::string   text;         // unquoted; quoting is added by Formatter
};

} // namespace iplusplusdme
