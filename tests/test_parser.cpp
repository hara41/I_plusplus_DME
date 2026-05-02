// Minimal round-trip smoke test exercising the v1.7 examples directly from
// the spec (sections 6.2.3.1, 6.2.4.1, 7.x).
#include "iplusplusdme/Formatter.hpp"
#include "iplusplusdme/Parser.hpp"

#include <cassert>
#include <iostream>
#include <variant>

using namespace iplusplusdme;

static int g_pass = 0, g_fail = 0;

#define CHECK(cond, msg) do {                                          \
    if (cond) { ++g_pass; }                                            \
    else { ++g_fail;                                                   \
        std::cerr << "FAIL " << __LINE__ << ": " << msg << '\n'; }     \
} while(0)

int main() {
    // ---- Tag ---------------------------------------------------------------
    {
        auto t = Tag::command(4711);
        CHECK(t.toString() == "04711", "Tag command formatting");
        auto p = Tag::parse("04711");
        CHECK(p && p->isCommand() && p->value() == 4711, "Tag parse 04711");

        auto e = Tag::event(553);
        CHECK(e.toString() == "E0553", "Event tag formatting");
        auto p2 = Tag::parse("E0553");
        CHECK(p2 && p2->isEvent() && p2->value() == 553, "Tag parse E0553");

        // E0000 is the unsolicited tag.
        auto u = Tag::parse("E0000");
        CHECK(u && u->isEvent() && u->isUnsolicited(), "Parse E0000");

        // 00000 is forbidden.
        CHECK(!Tag::parse("00000"), "00000 rejected");
    }

    // ---- Command parse / format -------------------------------------------
    {
        // Spec 6.2.3.1 example: "00001 Home()"
        auto cmd = Parser::parseCommandLine("00001 Home()");
        CHECK(cmd.tag.isCommand() && cmd.tag.value() == 1, "Tag of Home command");
        CHECK(cmd.method.name == "Home" && cmd.method.args.empty(), "Home() method");
        CHECK(Formatter::formatCommand(cmd) == "00001 Home()", "Round-trip Home");
    }
    {
        // Spec 6.2.3.1: "00002 GoTo(X(100))"
        auto cmd = Parser::parseCommandLine("00002 GoTo(X(100))");
        CHECK(cmd.method.name == "GoTo", "GoTo name");
        CHECK(cmd.method.args.size() == 1, "GoTo arg count");
        auto* p = std::get_if<std::shared_ptr<Property>>(&cmd.method.args[0]);
        CHECK(p && (*p)->name == "X" && (*p)->args.size() == 1 &&
              (*p)->args[0].text == "100", "GoTo X(100) decoded");
        CHECK(Formatter::formatCommand(cmd) == "00002 GoTo(X(100))",
              "Round-trip GoTo");
    }
    {
        // Spec 6.2.3.1 ResponseLine: "00005 # X(99.93), Y(17.148)"
        auto resp = Parser::parseResponseLine("00005 # X(99.93), Y(17.148)");
        auto* dr = std::get_if<DataResponse>(&resp);
        CHECK(dr && dr->properties.size() == 2, "Data has two properties");
        CHECK(dr->properties[0].name == "X" &&
              dr->properties[0].args[0].text == "99.93", "X value");
        CHECK(dr->properties[1].name == "Y" &&
              dr->properties[1].args[0].text == "17.148", "Y value");
    }
    {
        // Ack
        auto resp = Parser::parseResponseLine("00001 &");
        CHECK(std::holds_alternative<AckResponse>(resp), "Ack parsed");
        auto& ack = std::get<AckResponse>(resp);
        CHECK(Formatter::formatResponse(ack) == "00001 &", "Ack round-trip");
    }
    {
        // Error: '00003 ! Error(3, 2500, GoTo, "Machine limit encountered (Move Out Of Limits)")'
        std::string line = "00003 ! Error(3,2500,GoTo,\"Machine limit encountered (Move Out Of Limits)\")";
        auto resp = Parser::parseResponseLine(line);
        auto* er = std::get_if<ErrorResponse>(&resp);
        CHECK(er, "Error parsed");
        CHECK(er && er->info.code == 2500, "Error code 2500");
        CHECK(er && er->info.severity == Severity::UserErr, "Severity 3");
        CHECK(er && er->info.method == "GoTo", "F3 = GoTo");
    }
    {
        // OnMoveReportE event command (spec 6.2.4.1)
        auto cmd = Parser::parseCommandLine(
            "E0553 OnMoveReportE(Time(1),Dis(20),X(),Y(),Z())");
        CHECK(cmd.tag.isEvent() && cmd.tag.value() == 553, "ETag E0553");
        CHECK(cmd.method.name == "OnMoveReportE", "OnMoveReportE name");
        CHECK(cmd.method.args.size() == 5, "5 properties");
    }
    {
        // SetCsyTransformation with multiple numeric args (spec 7.4)
        auto cmd = Parser::parseCommandLine(
            "00009 SetCsyTransformation(PartCsy,10,20,30,0,0,0)");
        CHECK(cmd.method.args.size() == 7, "7 args incl name");
        CHECK(std::holds_alternative<NameArg>(cmd.method.args[0]),
              "First arg is a BasicName (PartCsy)");
    }
    {
        // PtMeas with nested IJK (spec 7.5)
        auto cmd = Parser::parseCommandLine(
            "00015 PtMeas(X(200),Y(250),Z(300),IJK(0,0,1))");
        CHECK(cmd.method.args.size() == 4, "4 args");
        auto* ijk = std::get_if<std::shared_ptr<Property>>(&cmd.method.args[3]);
        CHECK(ijk && (*ijk)->name == "IJK" && (*ijk)->args.size() == 3,
              "IJK has three numbers");
    }
    {
        // String argument (spec 7.x ChangeTool)
        auto cmd = Parser::parseCommandLine("00016 ChangeTool(\"X-Long\")");
        CHECK(cmd.method.args.size() == 1, "ChangeTool arg count");
        auto* s = std::get_if<StringArg>(&cmd.method.args[0]);
        CHECK(s && s->value == "X-Long", "String content");
        CHECK(Formatter::formatCommand(cmd) == "00016 ChangeTool(\"X-Long\")",
              "ChangeTool round-trip");
    }
    {
        // Unsolicited error (spec 6.2.4.1)
        auto resp = Parser::parseResponseLine(
            "E0000 ! Error(3,500,HealthCheck,\"Emergency stop\")");
        auto* er = std::get_if<ErrorResponse>(&resp);
        CHECK(er && er->tag.isUnsolicited(), "E0000 unsolicited");
        CHECK(er && er->info.code == 500, "Code 500");
    }
    {
        // Illegal tag rejected
        bool threw = false;
        try { Parser::parseCommandLine("0000a Home()"); }
        catch (const ParseError& e) { threw = e.code() == error_codes::IllegalTag; }
        CHECK(threw, "Illegal tag yields error 0001");
    }
    {
        // Errors table sanity
        CHECK(errorText(error_codes::IllegalTag) == "Illegal tag", "Err 0001 text");
        CHECK(errorText(2500) == "Machine limit encountered (Move Out Of Limits)",
              "Err 2500 text matches spec");
        CHECK(defaultSeverity(error_codes::ControllerCommFailure) == Severity::Fatal,
              "0503 is fatal");
    }

    std::cout << "passed: " << g_pass << "  failed: " << g_fail << '\n';
    return g_fail == 0 ? 0 : 1;
}
