#include <cstdio>
#include <cstdlib>
#include <functional>
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <string>
#include <vector>
#include <unistd.h>

#include "fabric/tram_design.h"

namespace {

using json = nlohmann::json;

void check(bool condition, const std::string& message) {
    if (!condition) {
        throw std::runtime_error(message);
    }
}

json readJsonFile(const std::string& path) {
    std::ifstream input(path);
    if (!input) {
        throw std::runtime_error("cannot read test JSON " + path);
    }
    json document;
    input >> document;
    return document;
}

struct TempJson {
    std::string path;

    TempJson(const std::string& name, const json& document) {
        path = "/tmp/tram-" + name + "-" + std::to_string(getpid()) + ".json";
        std::ofstream output(path);
        if (!output) {
            throw std::runtime_error("cannot write test JSON " + path);
        }
        output << document;
    }

    ~TempJson() {
        std::remove(path.c_str());
    }
};

const json& instanceById(const json& fabric, const std::string& id) {
    for (const auto& instance : fabric.at("instances")) {
        if (instance.at("id").get<std::string>() == id) {
            return instance;
        }
    }
    throw std::runtime_error("missing fabric instance " + id);
}

const CfgDataPacket& packetAt(const std::vector<CfgDataPacket>& packets, unsigned addr) {
    for (const auto& packet : packets) {
        if (packet.addr == addr) {
            return packet;
        }
    }
    throw std::runtime_error("missing configuration packet");
}

json mappingPackage(
    const TramDesign& design,
    const json& decisions,
    const json& io = json::array()
) {
    return {
        {"schema", "cgra-mapping/1"},
        {"fabric", design.fingerprint()},
        {"ii", 1},
        {"contexts", 1},
        {"decisions", decisions},
        {"io", io},
        {"provenance", {
            {"generator", "Grail.emit_mapping/1"},
            {"dfg", "focused-test"}
        }}
    };
}

void expectFabricError(const std::function<void()>& action, const std::string& text) {
    try {
        action();
    } catch (const FabricError& error) {
        check(
            std::string(error.what()).find(text) != std::string::npos,
            "unexpected FabricError: " + std::string(error.what())
        );
        return;
    }
    throw std::runtime_error("expected FabricError containing " + text);
}

void testFabricConformance(const TramDesign& design) {
    const json& fabric = design.fabricDocument();
    check(fabric.at("schema") == "cgra-fabric/1", "fabric schema");
    check(fabric.at("meta").at("fingerprint") == design.fingerprint(), "fingerprint stamp");
    check(fabric.at("meta").at("context_count") == 1, "native context capacity");
    check(fabric.at("instances").size() == 337, "complete ADG-backed instance coverage");
    check(fabric.at("types").size() == 21, "structurally identical ADG modules share types");
    check(fabric.at("nets").size() == 1072, "complete external and GPE-internal net coverage");
    std::size_t ioPads = 0;
    for (const auto& instance : fabric.at("instances")) {
        const std::string id = instance.at("id").get<std::string>();
        if (id.find("adg.io.") == 0) {
            ++ioPads;
        }
    }
    check(ioPads == 32, "complete top-level IO coverage");
    check(fabric.find("transport") == fabric.end(), "transport remains target-private");
    const std::string wire = fabric.dump();
    check(wire.find("cfg_blk_index") == std::string::npos, "configuration addresses stay private");
    check(wire.find("native_opc") == std::string::npos, "packed operation bits stay private");
    check(wire.find("\"binds\"") == std::string::npos, "no legacy direct bind declarations");

    const json& gpe = instanceById(fabric, "adg.gpe.28.alu");
    const json& aluType = fabric.at("types").at(gpe.at("type").get<std::string>());
    bool hasMul = false;
    bool hasMulImm0 = false;
    bool hasMulImm1 = false;
    for (const auto& candidate : aluType.at("templates")) {
        const std::string id = candidate.at("id").get<std::string>();
        if (id == "MUL") {
            hasMul = true;
            check(candidate.at("op") == "MUL", "MUL semantic operation");
            check(candidate.at("outs").at(0).at(1) == 1, "MUL native latency");
            check(candidate.find("immediates") == candidate.end(), "regular MUL has no literal");
        } else if (id == "MUL.imm0" || id == "MUL.imm1") {
            check(candidate.at("immediates").size() == 1, "one shared native constant");
            hasMulImm0 = hasMulImm0 || id == "MUL.imm0";
            hasMulImm1 = hasMulImm1 || id == "MUL.imm1";
        }
    }
    check(hasMul && hasMulImm0 && hasMulImm1, "generated operation template coverage");

    const json& operand = instanceById(fabric, "adg.gpe.28.operand0");
    const json& operandType = fabric.at("types").at(operand.at("type").get<std::string>());
    bool hasDelayFour = false;
    bool hasFeedback = false;
    for (const auto& candidate : operandType.at("templates")) {
        hasDelayFour = hasDelayFour || candidate.at("id") == "in0.delay4";
        hasFeedback = hasFeedback || candidate.at("id") == "feedback.delay0";
    }
    check(hasDelayFour, "maximum delay-pipe tap");
    check(hasFeedback, "native RF feedback route");

    const json& registered = instanceById(fabric, "adg.gib.20");
    const json& registeredType = fabric.at("types").at(registered.at("type").get<std::string>());
    bool hasRegisteredTrack = false;
    for (const auto& candidate : registeredType.at("templates")) {
        hasRegisteredTrack = hasRegisteredTrack || candidate.at("outs").at(0).at(1) == 1;
    }
    check(hasRegisteredTrack, "registered GIB track timing");

    const json& combinational = instanceById(fabric, "adg.gib.19");
    const json& combinationalType = fabric.at("types").at(combinational.at("type").get<std::string>());
    for (const auto& candidate : combinationalType.at("templates")) {
        check(candidate.at("outs").at(0).at(1) == 0, "unregistered GIB timing");
    }
}

void testFirMappingLowering(const TramDesign& design) {
    json decisions = json::array({
        {{"node", "mul"}, {"instance", "adg.gpe.28.alu"}, {"template", "MUL"}, {"time", 2}},
        {{"node", "x"}, {"instance", "adg.gpe.28.operand0"}, {"template", "in0.delay2"}, {"time", 0}},
        {{"node", "coef"}, {"instance", "adg.gpe.28.operand1"}, {"template", "in1.delay1"}, {"time", 1}}
    });
    const auto packets = design.lowerMapping(mappingPackage(design, decisions));
    const CfgDataPacket& packet = packetAt(packets, 0x071);
    check(packet.data.size() == 1, "FIR packet width");
    check(packet.data.at(0) == 0x000020a3, "FIR native ALU/mux/delay encoding");
}

void testArfFeedbackAndConstantLowering(const TramDesign& design) {
    json decisions = json::array({
        {
            {"node", "add"},
            {"instance", "adg.gpe.28.alu"},
            {"template", "ADD.imm1"},
            {"time", 4},
            {"binds", {{"const_operand1", "-3"}}}
        },
        {{"node", "state"}, {"instance", "adg.gpe.28.operand0"}, {"template", "feedback.delay2"}, {"time", 2}}
    });
    const auto packets = design.lowerMapping(mappingPackage(design, decisions));
    check(packetAt(packets, 0x070).data.at(0) == 0xfffffffd, "ARF signed constant encoding");
    check(packetAt(packets, 0x071).data.at(0) == 0x00009421, "ARF feedback/mux/delay encoding");
}

void testSwitchRouteLoweringAndConflict(const TramDesign& design) {
    json route = json::array({
        {{"node", "value"}, {"instance", "adg.gib.19"}, {"template", "in2.out3"}, {"time", 0}}
    });
    const auto packets = design.lowerMapping(mappingPackage(design, route));
    check(packetAt(packets, 0x04c).data.at(0) == 0x00003000, "GIB native mux encoding");

    json conflict = json::array({
        {{"node", "left"}, {"instance", "adg.gib.19"}, {"template", "in2.out3"}, {"time", 0}},
        {{"node", "right"}, {"instance", "adg.gib.19"}, {"template", "in4.out3"}, {"time", 0}}
    });
    expectFabricError(
        [&] { design.lowerMapping(mappingPackage(design, conflict)); },
        "conflicting native field"
    );
}

void testConfigurationConflicts(const TramDesign& design) {
    json conflictingDelay = json::array({
        {{"node", "add"}, {"instance", "adg.gpe.28.alu"}, {"template", "ADD"}, {"time", 2}},
        {{"node", "x"}, {"instance", "adg.gpe.28.operand0"}, {"template", "in0.delay2"}, {"time", 0}},
        {{"node", "state"}, {"instance", "adg.gpe.28.operand0"}, {"template", "feedback.delay1"}, {"time", 1}},
        {{"node", "y"}, {"instance", "adg.gpe.28.operand1"}, {"template", "in0.delay0"}, {"time", 2}}
    });
    expectFabricError(
        [&] { design.lowerMapping(mappingPackage(design, conflictingDelay)); },
        "conflicting native field"
    );

    json missingOperand = json::array({
        {{"node", "mul"}, {"instance", "adg.gpe.28.alu"}, {"template", "MUL"}, {"time", 1}},
        {{"node", "x"}, {"instance", "adg.gpe.28.operand0"}, {"template", "in0.delay1"}, {"time", 0}}
    });
    expectFabricError(
        [&] { design.lowerMapping(mappingPackage(design, missingOperand)); },
        "operand 1 is not configured"
    );

    json missingBind = json::array({
        {{"node", "add"}, {"instance", "adg.gpe.28.alu"}, {"template", "ADD.imm1"}, {"time", 0}},
        {{"node", "x"}, {"instance", "adg.gpe.28.operand0"}, {"template", "in0.delay0"}, {"time", 0}},
        {{"node", "y"}, {"instance", "adg.gpe.28.operand1"}, {"template", "in0.delay0"}, {"time", 0}}
    });
    expectFabricError(
        [&] { design.lowerMapping(mappingPackage(design, missingBind)); },
        "requires binds"
    );
}

void testMalformedMappingAndFingerprint(const TramDesign& design) {
    json package = mappingPackage(design, json::array());
    package["fabric"] = "sha256:wrong";
    expectFabricError([&] { design.lowerMapping(package); }, "does not match TramDesign");

    package = mappingPackage(design, json::array());
    package["extra"] = true;
    expectFabricError([&] { design.lowerMapping(package); }, "keys must be exactly");

    package = mappingPackage(design, json::array({{
        {"instance", "adg.gpe.28.alu"},
        {"template", "ADD"},
        {"time", 0}
    }}));
    expectFabricError([&] { design.lowerMapping(package); }, "unsupported or missing fields");

    package = mappingPackage(design, json::array({{
        {"node", "add"},
        {"instance", "adg.gpe.28.alu"},
        {"template", "ADD.imm0"},
        {"time", 0},
        {"binds", {{"const_operand0", 3}}}
    }}));
    expectFabricError([&] { design.lowerMapping(package); }, "decimal string");
}

void testUnsupportedOperation(const TramDesign& design) {
    json decisions = json::array({
        {{"node", "div"}, {"instance", "adg.gpe.28.alu"}, {"template", "DIV"}, {"time", 0}}
    });
    expectFabricError(
        [&] { design.lowerMapping(mappingPackage(design, decisions)); },
        "has no template DIV"
    );
}

void testZeroDelayConfiguration(const std::string& root) {
    json adg = readJsonFile(root + "/cgra-mg/src/main/resources/cgra_adg.json");
    adg["max_delay"] = 0;
    for (auto& module : adg.at("sub_modules")) {
        if (module.at("type") != "GPE") {
            continue;
        }
        json& attributes = module["attributes"];
        attributes["max_delay"] = 0;
        attributes["configuration"].erase("4");
        attributes["configuration"].erase("5");
    }
    TempJson zeroDelay("zero-delay-adg", adg);
    TramDesign design(
        zeroDelay.path,
        root + "/cgra-mg/src/main/resources/operations.json"
    );
    json decisions = json::array({
        {{"node", "add"}, {"instance", "adg.gpe.28.alu"}, {"template", "ADD"}, {"time", 0}},
        {{"node", "x"}, {"instance", "adg.gpe.28.operand0"}, {"template", "in0.delay0"}, {"time", 0}},
        {{"node", "y"}, {"instance", "adg.gpe.28.operand1"}, {"template", "in0.delay0"}, {"time", 0}}
    });
    check(!design.lowerMapping(mappingPackage(design, decisions)).empty(), "zero-delay lowering");

    json immediate = json::array({
        {
            {"node", "add"},
            {"instance", "adg.gpe.28.alu"},
            {"template", "ADD.imm1"},
            {"time", 0},
            {"binds", {{"const_operand1", "4"}}}
        },
        {{"node", "x"}, {"instance", "adg.gpe.28.operand0"}, {"template", "in0.delay0"}, {"time", 0}}
    });
    check(
        !design.lowerMapping(mappingPackage(design, immediate)).empty(),
        "zero-delay immediate lowering"
    );
}

void testOperationsDocumentMismatch(const std::string& root) {
    json operations = readJsonFile(root + "/cgra-mg/src/main/resources/operations.json");
    operations.at("Operations").at(0)["OPC"] = 127;
    TempJson mismatch("operations-mismatch", operations);
    try {
        TramDesign design(
            root + "/cgra-mg/src/main/resources/cgra_adg.json",
            mismatch.path
        );
    } catch (const std::runtime_error& error) {
        check(
            std::string(error.what()).find("different operations document") != std::string::npos,
            "unexpected operations mismatch error"
        );
        return;
    }
    throw std::runtime_error("distinct operations document was silently reused");
}

} // namespace

int main() {
    try {
        const std::string root = TRAM_SOURCE_DIR;
        TramDesign design(
            root + "/cgra-mg/src/main/resources/cgra_adg.json",
            root + "/cgra-mg/src/main/resources/operations.json"
        );
        testFabricConformance(design);
        testFirMappingLowering(design);
        testArfFeedbackAndConstantLowering(design);
        testSwitchRouteLoweringAndConflict(design);
        testConfigurationConflicts(design);
        testMalformedMappingAndFingerprint(design);
        testUnsupportedOperation(design);
        testZeroDelayConfiguration(root);
        testOperationsDocumentMismatch(root);
        std::cout << "tram_design_test: passed\n";
        return EXIT_SUCCESS;
    } catch (const std::exception& error) {
        std::cerr << "tram_design_test: " << error.what() << "\n";
        return EXIT_FAILURE;
    }
}
