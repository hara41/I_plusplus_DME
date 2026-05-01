// SPDX-License-Identifier: MIT
// Reference simulator implementing a "Manual Machine w. Tactile Probe" /
// "CNC Machine w. Tactile Probe" subset (spec 5.3 / 6.3).
//
// Implemented commands (v1.7):
//   Server methods (6.3.1):
//     StartSession, EndSession, StopAllDaemons, ClearAllErrors
//   DME methods (6.3.2):
//     GetDMEVersion, GetMachineClass, Home, IsHomed, EnableUser,
//     DisableUser, IsUserEnabled, Get, GoTo, PtMeas
//   Properties (6.3.6 / 6.3.7):
//     GetProp, SetProp, EnumProp, EnumAllProp
//   Coordinate system (6.3.3):
//     SetCoordSystem, GetCoordSystem, SetCsyTransformation
//
// Vendor extensions and the more elaborate Scanning / FormTester / Rotary
// table commands (chapters 11 - 13) are intentionally left as TODOs;
// add handlers in the constructor following the same pattern.
#pragma once

#include "Server.hpp"

#include <array>
#include <map>
#include <mutex>
#include <string>

namespace iplusplusdme {

class Simulator : public Server {
public:
    Simulator();

    /// Override the static machine class string returned by GetMachineClass().
    /// Default: "CartCMM_ToolChanger_TouchTrigger_Fixed_Cartesian"
    void setMachineClass(std::string s);

private:
    void registerAll();

    // ---- handlers ----
    void onStartSession (TransactionContext&, const Method&);
    void onEndSession   (TransactionContext&, const Method&);
    void onGetDMEVersion(TransactionContext&, const Method&);
    void onGetMachineClass(TransactionContext&, const Method&);
    void onHome         (TransactionContext&, const Method&);
    void onIsHomed      (TransactionContext&, const Method&);
    void onEnableUser   (TransactionContext&, const Method&);
    void onDisableUser  (TransactionContext&, const Method&);
    void onIsUserEnabled(TransactionContext&, const Method&);
    void onGet          (TransactionContext&, const Method&);
    void onGoTo         (TransactionContext&, const Method&);
    void onPtMeas       (TransactionContext&, const Method&);
    void onClearAll     (TransactionContext&, const Method&);
    void onStopAllDaemons(TransactionContext&, const Method&);
    void onSetCoordSystem(TransactionContext&, const Method&);
    void onGetCoordSystem(TransactionContext&, const Method&);
    void onSetCsyTransformation(TransactionContext&, const Method&);

    // ---- machine state ----
    mutable std::mutex          stateMu_;
    std::array<double, 3>       position_{0.0, 0.0, 0.0};       // mm, X Y Z
    bool                        homed_       = false;
    bool                        userEnabled_ = false;
    std::string                 activeCsy_   = "MachineCsy";
    std::map<std::string,
             std::array<double, 6>> csys_;     // 6 = (tx,ty,tz, rx,ry,rz)
    std::string                 machineClass_ =
        "CartCMM_ToolChanger_TouchTrigger_Fixed_Cartesian";
};

} // namespace iplusplusdme
