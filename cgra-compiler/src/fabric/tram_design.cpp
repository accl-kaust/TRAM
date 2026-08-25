#include "fabric/tram_design.h"

#include <algorithm>
#include <array>
#include <cctype>
#include <cstdint>
#include <fstream>
#include <iomanip>
#include <limits>
#include <sstream>

#include "op/operations.h"

namespace {

using json = nlohmann::json;

json pinResource(const std::string& id, int width) {
    return {{"id", id}, {"kind", "pin"}, {"width", width}};
}

json internalResource(const std::string& id, int capacity) {
    return {{"id", id}, {"kind", "internal"}, {"cap", capacity}};
}

json atAllocation(const std::string& resource, int at) {
    return {{"res", resource}, {"n", 1}, {"at", at}};
}

std::set<std::string> keys(const json& object) {
    std::set<std::string> result;
    for (auto it = object.begin(); it != object.end(); ++it) {
        result.insert(it.key());
    }
    return result;
}

void requireObject(const json& value, const std::string& where) {
    if (!value.is_object()) {
        throw FabricError(where + " must be an object");
    }
}

void requireArray(const json& value, const std::string& where) {
    if (!value.is_array()) {
        throw FabricError(where + " must be an array");
    }
}

std::string requireString(const json& value, const std::string& where) {
    if (!value.is_string() || value.get<std::string>().empty()) {
        throw FabricError(where + " must be a nonempty string");
    }
    return value.get<std::string>();
}

int requireInteger(const json& value, const std::string& where, int minimum) {
    if (!value.is_number_integer()) {
        throw FabricError(where + " must be an integer >= " + std::to_string(minimum));
    }
    const long long result = value.get<long long>();
    if (result < minimum || result > std::numeric_limits<int>::max()) {
        throw FabricError(where + " must be an integer >= " + std::to_string(minimum));
    }
    return static_cast<int>(result);
}

uint32_t rotateRight(uint32_t value, uint32_t count) {
    return (value >> count) | (value << (32 - count));
}

std::string sha256(const std::string& input) {
    static const uint32_t constants[64] = {
        0x428a2f98, 0x71374491, 0xb5c0fbcf, 0xe9b5dba5,
        0x3956c25b, 0x59f111f1, 0x923f82a4, 0xab1c5ed5,
        0xd807aa98, 0x12835b01, 0x243185be, 0x550c7dc3,
        0x72be5d74, 0x80deb1fe, 0x9bdc06a7, 0xc19bf174,
        0xe49b69c1, 0xefbe4786, 0x0fc19dc6, 0x240ca1cc,
        0x2de92c6f, 0x4a7484aa, 0x5cb0a9dc, 0x76f988da,
        0x983e5152, 0xa831c66d, 0xb00327c8, 0xbf597fc7,
        0xc6e00bf3, 0xd5a79147, 0x06ca6351, 0x14292967,
        0x27b70a85, 0x2e1b2138, 0x4d2c6dfc, 0x53380d13,
        0x650a7354, 0x766a0abb, 0x81c2c92e, 0x92722c85,
        0xa2bfe8a1, 0xa81a664b, 0xc24b8b70, 0xc76c51a3,
        0xd192e819, 0xd6990624, 0xf40e3585, 0x106aa070,
        0x19a4c116, 0x1e376c08, 0x2748774c, 0x34b0bcb5,
        0x391c0cb3, 0x4ed8aa4a, 0x5b9cca4f, 0x682e6ff3,
        0x748f82ee, 0x78a5636f, 0x84c87814, 0x8cc70208,
        0x90befffa, 0xa4506ceb, 0xbef9a3f7, 0xc67178f2
    };
    uint32_t state[8] = {
        0x6a09e667, 0xbb67ae85, 0x3c6ef372, 0xa54ff53a,
        0x510e527f, 0x9b05688c, 0x1f83d9ab, 0x5be0cd19
    };
    std::vector<uint8_t> bytes(input.begin(), input.end());
    const uint64_t bitLength = static_cast<uint64_t>(bytes.size()) * 8;
    bytes.push_back(0x80);
    while ((bytes.size() % 64) != 56) {
        bytes.push_back(0);
    }
    for (int shift = 56; shift >= 0; shift -= 8) {
        bytes.push_back(static_cast<uint8_t>(bitLength >> shift));
    }
    for (std::size_t offset = 0; offset < bytes.size(); offset += 64) {
        uint32_t words[64];
        for (int index = 0; index < 16; ++index) {
            const std::size_t base = offset + static_cast<std::size_t>(index) * 4;
            words[index] =
                (static_cast<uint32_t>(bytes[base]) << 24) |
                (static_cast<uint32_t>(bytes[base + 1]) << 16) |
                (static_cast<uint32_t>(bytes[base + 2]) << 8) |
                static_cast<uint32_t>(bytes[base + 3]);
        }
        for (int index = 16; index < 64; ++index) {
            const uint32_t s0 =
                rotateRight(words[index - 15], 7) ^
                rotateRight(words[index - 15], 18) ^
                (words[index - 15] >> 3);
            const uint32_t s1 =
                rotateRight(words[index - 2], 17) ^
                rotateRight(words[index - 2], 19) ^
                (words[index - 2] >> 10);
            words[index] = words[index - 16] + s0 + words[index - 7] + s1;
        }
        uint32_t a = state[0];
        uint32_t b = state[1];
        uint32_t c = state[2];
        uint32_t d = state[3];
        uint32_t e = state[4];
        uint32_t f = state[5];
        uint32_t g = state[6];
        uint32_t h = state[7];
        for (int index = 0; index < 64; ++index) {
            const uint32_t sum1 =
                rotateRight(e, 6) ^ rotateRight(e, 11) ^ rotateRight(e, 25);
            const uint32_t choose = (e & f) ^ ((~e) & g);
            const uint32_t temporary1 = h + sum1 + choose + constants[index] + words[index];
            const uint32_t sum0 =
                rotateRight(a, 2) ^ rotateRight(a, 13) ^ rotateRight(a, 22);
            const uint32_t majority = (a & b) ^ (a & c) ^ (b & c);
            const uint32_t temporary2 = sum0 + majority;
            h = g;
            g = f;
            f = e;
            e = d + temporary1;
            d = c;
            c = b;
            b = a;
            a = temporary1 + temporary2;
        }
        state[0] += a;
        state[1] += b;
        state[2] += c;
        state[3] += d;
        state[4] += e;
        state[5] += f;
        state[6] += g;
        state[7] += h;
    }
    std::ostringstream output;
    output << std::hex << std::setfill('0');
    for (uint32_t word : state) {
        output << std::setw(8) << word;
    }
    return output.str();
}

} // namespace

TramDesign::TramDesign(
    const std::string& adgFilename,
    const std::string& operationsFilename
) :
    _adgSource(readJson(adgFilename, "ADG"))
{
    Operations::Instance(operationsFilename);
    _adgIr.reset(new ADGIR(_adgSource));
    _adg = _adgIr->getADG();
    composeFabric();
}

json TramDesign::readJson(const std::string& filename, const std::string& label) {
    std::ifstream input(filename);
    if (!input) {
        throw FabricError("cannot open " + label + " file: " + filename);
    }
    try {
        json result;
        input >> result;
        return result;
    } catch (const std::exception& error) {
        throw FabricError("cannot parse " + label + " file " + filename + ": " + error.what());
    }
}

std::string TramDesign::structuralFingerprint(const json& document) {
    json structural = document;
    structural.erase("meta");
    structural.erase("tech");
    return "sha256:" + sha256(structural.dump());
}

void TramDesign::addGpe(
    const json& instance,
    json& types,
    json& instances,
    std::map<std::string, std::set<std::string>>& nets
) {
    const int nodeId = instance.at("id").get<int>();
    const int moduleId = instance.at("module_id").get<int>();
    GPENode* node = dynamic_cast<GPENode*>(_adg->node(nodeId));
    if (node == nullptr) {
        throw FabricError("ADG node " + std::to_string(nodeId) + " is not a GPE");
    }
    ADG* subAdg = node->subADG();
    int aluId = -1;
    for (const auto& entry : subAdg->nodes()) {
        if (entry.second->type() == "ALU") {
            aluId = entry.first;
            break;
        }
    }
    if (aluId < 0) {
        throw FabricError("GPE " + std::to_string(nodeId) + " has no native ALU");
    }

    std::vector<OperandNative> operands;
    for (int operandIndex = 0; operandIndex < node->numOperands(); ++operandIndex) {
        OperandNative operand;
        const std::set<int>& physicalInputs = node->operandInputs(operandIndex);
        operand.physicalInputs.assign(physicalInputs.begin(), physicalInputs.end());
        if (operand.physicalInputs.empty()) {
            throw FabricError("GPE " + std::to_string(nodeId) + " operand has no ADG inputs");
        }
        for (int physical : operand.physicalInputs) {
            const auto targets = subAdg->input(physical);
            if (targets.size() != 1) {
                throw FabricError("GPE input does not resolve to exactly one native mux");
            }
            const std::pair<int, int> target = *targets.begin();
            if (operand.muxId < 0) {
                operand.muxId = target.first;
            } else if (operand.muxId != target.first) {
                throw FabricError("GPE operand inputs resolve to different native muxes");
            }
            operand.physicalSelect[physical] = target.second;
        }
        ADGNode* mux = subAdg->node(operand.muxId);
        if (mux == nullptr || mux->type() != "Muxn" || mux->output(0).size() != 1) {
            throw FabricError("GPE operand mux does not resolve to a DelayPipe");
        }
        operand.delayId = mux->output(0).begin()->first;
        ADGNode* delay = subAdg->node(operand.delayId);
        if (delay == nullptr || delay->type() != "DelayPipe") {
            throw FabricError("GPE operand route does not own a DelayPipe");
        }
        for (const auto& input : mux->inputs()) {
            ADGNode* source = subAdg->node(input.second.first);
            if (source == nullptr) {
                continue;
            }
            if (source->type() == "Const") {
                operand.constId = source->id();
                operand.constSelect = input.first;
            } else if (source->type() == "RF") {
                operand.feedbackSelect = input.first;
            }
        }
        if (operand.constId < 0 || operand.constSelect < 0 || operand.feedbackSelect < 0) {
            throw FabricError("GPE operand mux lacks Const or RF native inputs");
        }
        operands.push_back(operand);
    }
    _gpeOperands[nodeId] = operands;

    const std::string base = "adg.gpe." + std::to_string(nodeId);
    const std::string aluInstanceId = base + ".alu";
    const std::string aluTypeId = "tram.gpe.m" + std::to_string(moduleId) + ".alu";
    if (types.find(aluTypeId) == types.end()) {
        json resources = json::array();
        for (int operand = 0; operand < node->numOperands(); ++operand) {
            resources.push_back(pinResource("operand" + std::to_string(operand), node->bitWidth()));
        }
        resources.push_back(pinResource("out0", node->bitWidth()));
        resources.push_back(internalResource("issue", 1));
        resources.push_back(internalResource("rf_words", node->numRfReg()));
        json templates = json::array();
        for (const std::string& operation : node->operations()) {
            if (!Operations::opCapable(operation)) {
                throw FabricError("unsupported generated operation " + operation);
            }
            const int inputCount = Operations::numOperands(operation);
            const int outputCount = Operations::numRes(operation);
            const int latency = Operations::latency(operation);
            if (inputCount < 0 || inputCount > node->numOperands() || outputCount != 1 || latency < 0) {
                throw FabricError("operation " + operation + " has an unsupported native signature");
            }
            json inputs = json::array();
            json outputs = json::array();
            json allocations = json::array();
            allocations.push_back(atAllocation("issue", 0));
            for (int operand = 0; operand < inputCount; ++operand) {
                const std::string pin = "operand" + std::to_string(operand);
                inputs.push_back(json::array({pin, 0}));
                allocations.push_back(atAllocation(pin, 0));
            }
            outputs.push_back(json::array({"out0", latency}));
            allocations.push_back(atAllocation("out0", latency));
            if (latency == 0) {
                allocations.push_back(atAllocation("rf_words", 0));
            } else {
                allocations.push_back({
                    {"res", "rf_words"},
                    {"n", 1},
                    {"span", json::array({0, latency - 1})}
                });
            }
            for (int immediateOperand = -1; immediateOperand < inputCount; ++immediateOperand) {
                const std::string templateId = immediateOperand < 0
                    ? operation
                    : operation + ".imm" + std::to_string(immediateOperand);
                json declaration = {
                    {"id", templateId},
                    {"role", "exec"},
                    {"op", operation},
                    {"ins", inputs},
                    {"outs", outputs},
                    {"am", allocations}
                };
                if (immediateOperand >= 0) {
                    declaration["immediates"] = json::array({{
                        {"input", "operand" + std::to_string(immediateOperand)},
                        {"bind", "const_operand" + std::to_string(immediateOperand)}
                    }});
                } else if (Operations::isCommutative(operation) && inputCount >= 2) {
                    declaration["sym"] = json::array({
                        json::array({"operand0", "operand1"})
                    });
                }
                templates.push_back(declaration);
            }
        }
        types[aluTypeId] = {
            {"resources", resources},
            {"templates", templates},
            {"attrs", {{"adg_module_id", moduleId}, {"native_component", "ALU_RF"}}}
        };
    }
    instances.push_back({
        {"id", aluInstanceId},
        {"type", aluTypeId},
        {"attrs", {
            {"adg_node_id", nodeId},
            {"x", node->x()},
            {"y", node->y()},
            {"part", "alu"}
        }}
    });
    InstanceRuntime aluRuntime;
    aluRuntime.typeId = aluTypeId;
    for (const std::string& operation : node->operations()) {
        const int inputCount = Operations::numOperands(operation);
        for (int immediateOperand = -1; immediateOperand < inputCount; ++immediateOperand) {
            TemplateRuntime runtime;
            runtime.kind = AluTemplate;
            runtime.nodeId = nodeId;
            runtime.nativeId = aluId;
            runtime.operation = operation;
            const std::string templateId = immediateOperand < 0
                ? operation
                : operation + ".imm" + std::to_string(immediateOperand);
            if (immediateOperand >= 0) {
                runtime.immediateBinds.insert(
                    "const_operand" + std::to_string(immediateOperand)
                );
            }
            aluRuntime.templates[templateId] = runtime;
        }
    }
    _instances[aluInstanceId] = aluRuntime;

    for (int operandIndex = 0; operandIndex < node->numOperands(); ++operandIndex) {
        const OperandNative& native = operands.at(operandIndex);
        const std::string operandInstanceId =
            base + ".operand" + std::to_string(operandIndex);
        const std::string operandTypeId =
            "tram.gpe.m" + std::to_string(moduleId) + ".operand" +
            std::to_string(operandIndex);
        if (types.find(operandTypeId) == types.end()) {
            json resources = json::array();
            for (std::size_t local = 0; local < native.physicalInputs.size(); ++local) {
                resources.push_back(pinResource("in" + std::to_string(local), node->bitWidth()));
            }
            resources.push_back(pinResource("feedback", node->bitWidth()));
            resources.push_back(pinResource("out", node->bitWidth()));
            resources.push_back(internalResource("select", 1));
            for (int stage = 0; stage < node->maxDelay(); ++stage) {
                resources.push_back(internalResource("delay_stage" + std::to_string(stage), 1));
            }
            json templates = json::array();
            std::vector<std::pair<std::string, int>> sources;
            for (std::size_t local = 0; local < native.physicalInputs.size(); ++local) {
                sources.push_back(std::make_pair(
                    "in" + std::to_string(local),
                    native.physicalInputs.at(local)
                ));
            }
            sources.push_back(std::make_pair("feedback", -1));
            for (const auto& source : sources) {
                for (int delay = 0; delay <= node->maxDelay(); ++delay) {
                    json allocations = json::array({
                        atAllocation(source.first, 0),
                        atAllocation("select", 0),
                        atAllocation("out", delay)
                    });
                    for (int stage = 0; stage < delay; ++stage) {
                        allocations.push_back(atAllocation(
                            "delay_stage" + std::to_string(stage),
                            stage
                        ));
                    }
                    templates.push_back({
                        {"id", source.first + ".delay" + std::to_string(delay)},
                        {"role", "route"},
                        {"op", "ROUTE"},
                        {"ins", json::array({json::array({source.first, 0})})},
                        {"outs", json::array({json::array({"out", delay})})},
                        {"am", allocations},
                        {"hop_weight", 0}
                    });
                }
            }
            types[operandTypeId] = {
                {"resources", resources},
                {"templates", templates},
                {"attrs", {
                    {"adg_module_id", moduleId},
                    {"native_component", "Muxn_DelayPipe"},
                    {"max_delay", node->maxDelay()}
                }}
            };
        }
        instances.push_back({
            {"id", operandInstanceId},
            {"type", operandTypeId},
            {"attrs", {
                {"adg_node_id", nodeId},
                {"x", node->x()},
                {"y", node->y()},
                {"operand", operandIndex}
            }}
        });
        InstanceRuntime operandRuntime;
        operandRuntime.typeId = operandTypeId;
        for (std::size_t local = 0; local < native.physicalInputs.size(); ++local) {
            const int physical = native.physicalInputs.at(local);
            for (int delay = 0; delay <= node->maxDelay(); ++delay) {
                TemplateRuntime runtime;
                runtime.kind = OperandTemplate;
                runtime.nodeId = nodeId;
                runtime.operand = operandIndex;
                runtime.sourcePort = physical;
                runtime.muxId = native.muxId;
                runtime.muxSelect = native.physicalSelect.at(physical);
                runtime.delayId = native.delayId;
                runtime.delay = delay;
                operandRuntime.templates[
                    "in" + std::to_string(local) + ".delay" + std::to_string(delay)
                ] = runtime;
            }
        }
        for (int delay = 0; delay <= node->maxDelay(); ++delay) {
            TemplateRuntime runtime;
            runtime.kind = OperandTemplate;
            runtime.nodeId = nodeId;
            runtime.operand = operandIndex;
            runtime.sourcePort = -1;
            runtime.muxId = native.muxId;
            runtime.muxSelect = native.feedbackSelect;
            runtime.delayId = native.delayId;
            runtime.delay = delay;
            operandRuntime.templates["feedback.delay" + std::to_string(delay)] = runtime;
        }
        _instances[operandInstanceId] = operandRuntime;
        const std::string routeOutput = operandInstanceId + ".out";
        nets[routeOutput].insert(routeOutput);
        nets[routeOutput].insert(
            aluInstanceId + ".operand" + std::to_string(operandIndex)
        );
    }

    const std::string gpeOutput = aluInstanceId + ".out0";
    nets[gpeOutput].insert(gpeOutput);
    for (int operandIndex = 0; operandIndex < node->numOperands(); ++operandIndex) {
        nets[gpeOutput].insert(
            base + ".operand" + std::to_string(operandIndex) + ".feedback"
        );
    }
}

void TramDesign::addSwitch(
    const json& instance,
    json& types,
    json& instances
) {
    const int nodeId = instance.at("id").get<int>();
    ADGNode* node = _adg->node(nodeId);
    const std::string nodeType = node->type();
    std::string lowerType = nodeType;
    std::transform(lowerType.begin(), lowerType.end(), lowerType.begin(), ::tolower);
    const std::string instanceId = "adg." + lowerType + "." + std::to_string(nodeId);
    const int moduleId = instance.at("module_id").get<int>();
    const bool trackRegistered =
        nodeType == "GIB" && instance.value("track_reged", false);
    const std::string typeId =
        "tram." + lowerType + ".m" + std::to_string(moduleId) +
        (nodeType == "GIB" ? (trackRegistered ? ".registered" : ".unregistered") : "");
    json resources = json::array();
    for (int input = 0; input < node->numInputs(); ++input) {
        resources.push_back(pinResource("in" + std::to_string(input), node->bitWidth()));
    }
    for (int output = 0; output < node->numOutputs(); ++output) {
        resources.push_back(pinResource("out" + std::to_string(output), node->bitWidth()));
    }
    ADG* subAdg = node->subADG();
    std::map<int, int> outputMux;
    for (int output = 0; output < node->numOutputs(); ++output) {
        const std::pair<int, int> source = subAdg->output(output);
        if (source.first != subAdg->id()) {
            outputMux[output] = source.first;
            resources.push_back(internalResource("select" + std::to_string(output), 1));
        }
    }
    json templates = json::array();
    InstanceRuntime runtimeInstance;
    runtimeInstance.typeId = typeId;
    for (int output = 0; output < node->numOutputs(); ++output) {
        for (int input : node->out2ins(output)) {
            const std::string templateId =
                "in" + std::to_string(input) + ".out" + std::to_string(output);
            int delay = 0;
            if (nodeType == "GIB") {
                GIBNode* gib = dynamic_cast<GIBNode*>(node);
                delay = gib->outReged(output) ? 1 : 0;
            }
            json allocations = json::array({
                atAllocation("in" + std::to_string(input), 0),
                atAllocation("out" + std::to_string(output), delay)
            });
            TemplateRuntime runtime;
            runtime.kind = SwitchTemplate;
            runtime.nodeId = nodeId;
            runtime.sourcePort = input;
            runtime.destinationPort = output;
            auto muxEntry = outputMux.find(output);
            if (muxEntry != outputMux.end()) {
                runtime.muxId = muxEntry->second;
                ADGNode* mux = subAdg->node(runtime.muxId);
                bool found = false;
                for (const auto& muxInput : mux->inputs()) {
                    if (muxInput.second.second == input) {
                        runtime.muxSelect = muxInput.first;
                        found = true;
                        break;
                    }
                }
                if (!found) {
                    throw FabricError("switch route does not resolve to a native mux input");
                }
                allocations.push_back(atAllocation("select" + std::to_string(output), 0));
            }
            templates.push_back({
                {"id", templateId},
                {"role", "route"},
                {"op", "ROUTE"},
                {"ins", json::array({
                    json::array({"in" + std::to_string(input), 0})
                })},
                {"outs", json::array({
                    json::array({"out" + std::to_string(output), delay})
                })},
                {"am", allocations},
                {"hop_weight", 1}
            });
            runtimeInstance.templates[templateId] = runtime;
        }
    }
    if (types.find(typeId) == types.end()) {
        types[typeId] = {
            {"resources", resources},
            {"templates", templates},
            {"attrs", {
                {"adg_module_id", moduleId},
                {"native_component", nodeType},
                {"track_registered", trackRegistered}
            }}
        };
    }
    instances.push_back({
        {"id", instanceId},
        {"type", typeId},
        {"attrs", {
            {"adg_node_id", nodeId},
            {"x", node->x()},
            {"y", node->y()}
        }}
    });
    _instances[instanceId] = runtimeInstance;
}

std::string TramDesign::endpoint(
    int nodeId,
    const std::string& type,
    int port,
    bool source
) const {
    std::string lowerType = type;
    std::transform(lowerType.begin(), lowerType.end(), lowerType.begin(), ::tolower);
    if (type != "GPE") {
        return "adg." + lowerType + "." + std::to_string(nodeId) +
            (source ? ".out" : ".in") + std::to_string(port);
    }
    const std::string base = "adg.gpe." + std::to_string(nodeId);
    if (source) {
        if (port != 0) {
            throw FabricError("GPE source port is not represented by native RTL");
        }
        return base + ".alu.out0";
    }
    auto operands = _gpeOperands.find(nodeId);
    if (operands == _gpeOperands.end()) {
        throw FabricError("unknown GPE endpoint " + std::to_string(nodeId));
    }
    for (std::size_t operand = 0; operand < operands->second.size(); ++operand) {
        const std::vector<int>& physical = operands->second.at(operand).physicalInputs;
        auto found = std::find(physical.begin(), physical.end(), port);
        if (found != physical.end()) {
            const int local = static_cast<int>(found - physical.begin());
            return base + ".operand" + std::to_string(operand) +
                ".in" + std::to_string(local);
        }
    }
    throw FabricError("GPE input port does not resolve to an operand mux");
}

void TramDesign::composeFabric() {
    requireObject(_adgSource, "ADG root");
    const int dataWidth = requireInteger(_adgSource.at("data_width"), "ADG data_width", 1);
    const int rows = requireInteger(_adgSource.at("num_row"), "ADG num_row", 1);
    const int columns = requireInteger(_adgSource.at("num_colum"), "ADG num_colum", 1);
    requireArray(_adgSource.at("sub_modules"), "ADG sub_modules");
    requireArray(_adgSource.at("instances"), "ADG instances");
    requireObject(_adgSource.at("connections"), "ADG connections");
    std::set<int> moduleIds;
    for (const auto& module : _adgSource.at("sub_modules")) {
        moduleIds.insert(module.at("id").get<int>());
    }

    json types = json::object();
    types["tram.input_pad"] = {
        {"resources", json::array({pinResource("out", dataWidth)})},
        {"templates", json::array({{
            {"id", "input"},
            {"role", "exec"},
            {"op", "INPUT"},
            {"ins", json::array()},
            {"outs", json::array({json::array({"out", 0})})},
            {"am", json::array({atAllocation("out", 0)})}
        }})}
    };
    types["tram.output_pad"] = {
        {"resources", json::array({pinResource("in", dataWidth)})},
        {"templates", json::array({{
            {"id", "output"},
            {"role", "exec"},
            {"op", "OUTPUT"},
            {"ins", json::array({json::array({"in", 0})})},
            {"outs", json::array()},
            {"am", json::array({atAllocation("in", 0)})}
        }})}
    };

    json instances = json::array();
    const int inputCount = requireInteger(_adgSource.at("num_input"), "ADG num_input", 0);
    const int outputCount = requireInteger(_adgSource.at("num_output"), "ADG num_output", 0);
    for (int index = 0; index < inputCount; ++index) {
        const std::string id = "adg.io.input." + std::to_string(index);
        instances.push_back({{"id", id}, {"type", "tram.input_pad"}, {"attrs", {{"port", index}}}});
        InstanceRuntime runtime;
        runtime.typeId = "tram.input_pad";
        runtime.ioDirection = "input";
        TemplateRuntime input;
        input.kind = InputPadTemplate;
        runtime.templates["input"] = input;
        _instances[id] = runtime;
    }
    for (int index = 0; index < outputCount; ++index) {
        const std::string id = "adg.io.output." + std::to_string(index);
        instances.push_back({{"id", id}, {"type", "tram.output_pad"}, {"attrs", {{"port", index}}}});
        InstanceRuntime runtime;
        runtime.typeId = "tram.output_pad";
        runtime.ioDirection = "output";
        TemplateRuntime output;
        output.kind = OutputPadTemplate;
        runtime.templates["output"] = output;
        _instances[id] = runtime;
    }

    std::map<std::string, std::set<std::string>> nets;
    for (const auto& instance : _adgSource.at("instances")) {
        const std::string type = instance.at("type").get<std::string>();
        if (type == "This") {
            continue;
        }
        const int moduleId = instance.at("module_id").get<int>();
        if (moduleIds.count(moduleId) == 0) {
            throw FabricError("ADG instance references unknown module " + std::to_string(moduleId));
        }
        if (type == "GPE") {
            addGpe(instance, types, instances, nets);
        } else if (type == "GIB" || type == "IB" || type == "OB") {
            addSwitch(instance, types, instances);
        } else {
            throw FabricError("unsupported top-level ADG node type " + type);
        }
    }

    for (auto connection = _adgSource.at("connections").begin();
         connection != _adgSource.at("connections").end(); ++connection) {
        const json& link = connection.value();
        if (!link.is_array() || link.size() != 6) {
            throw FabricError("ADG connection must contain six fields");
        }
        const int sourceId = link.at(0).get<int>();
        const std::string sourceType = link.at(1).get<std::string>();
        const int sourcePort = link.at(2).get<int>();
        const int destinationId = link.at(3).get<int>();
        const std::string destinationType = link.at(4).get<std::string>();
        const int destinationPort = link.at(5).get<int>();
        const std::string source = sourceType == "This"
            ? "adg.io.input." + std::to_string(sourcePort) + ".out"
            : endpoint(sourceId, sourceType, sourcePort, true);
        const std::string destination = destinationType == "This"
            ? "adg.io.output." + std::to_string(destinationPort) + ".in"
            : endpoint(destinationId, destinationType, destinationPort, false);
        nets[source].insert(source);
        nets[source].insert(destination);
    }

    std::vector<json> sortedInstances;
    for (const auto& instance : instances) {
        sortedInstances.push_back(instance);
    }
    std::sort(sortedInstances.begin(), sortedInstances.end(), [](const json& lhs, const json& rhs) {
        return lhs.at("id").get<std::string>() < rhs.at("id").get<std::string>();
    });
    instances = json::array();
    for (const auto& instance : sortedInstances) {
        instances.push_back(instance);
    }

    json netDeclarations = json::array();
    for (const auto& net : nets) {
        if (net.second.size() < 2) {
            throw FabricError("fabric net " + net.first + " has fewer than two pins");
        }
        json pins = json::array();
        for (const std::string& pin : net.second) {
            pins.push_back(pin);
        }
        netDeclarations.push_back({{"w", dataWidth}, {"pins", pins}});
    }

    _fabric = {
        {"schema", "cgra-fabric/1"},
        {"meta", {
            {"generator", "TRAM CGRA-MG TramDesign"},
            {"name", _adgSource.value("top_module", std::string("CGRA"))},
            {"context_count", 1},
            {"data_width", dataWidth}
        }},
        {"types", types},
        {"instances", instances},
        {"nets", netDeclarations},
        {"attrs", {
            {"context_count", 1},
            {"data_width", dataWidth},
        }},
        {"grid", {{"rows", rows}, {"cols", columns}, {"topology", "TRAM"}}}
    };
    _fingerprint = structuralFingerprint(_fabric);
    _fabric["meta"]["fingerprint"] = _fingerprint;
}

void TramDesign::writeFabric(const std::string& filename) const {
    std::ofstream output(filename);
    if (!output) {
        throw FabricError("cannot open fabric output: " + filename);
    }
    output << std::setw(2) << _fabric << "\n";
}

CfgData TramDesign::decimalCfgData(
    const std::string& value,
    int width,
    const std::string& where
) {
    if (value.empty()) {
        throw FabricError(where + " must be a decimal string");
    }
    std::size_t position = 0;
    const bool negative = value.at(0) == '-';
    if (negative) {
        position = 1;
    }
    if (position == value.size()) {
        throw FabricError(where + " must be a decimal string");
    }
    for (std::size_t index = position; index < value.size(); ++index) {
        const unsigned char character = static_cast<unsigned char>(value.at(index));
        if (character < '0' || character > '9') {
            throw FabricError(where + " must be a decimal string");
        }
    }
    const std::size_t words = static_cast<std::size_t>((width + 31) / 32);
    std::vector<uint32_t> magnitude(words, 0);
    for (; position < value.size(); ++position) {
        uint64_t carry = static_cast<uint64_t>(value.at(position) - '0');
        for (std::size_t word = 0; word < words; ++word) {
            const uint64_t next = static_cast<uint64_t>(magnitude.at(word)) * 10 + carry;
            magnitude.at(word) = static_cast<uint32_t>(next);
            carry = next >> 32;
        }
    }
    const int highBits = width % 32;
    const uint32_t highMask = highBits == 0 ? 0xffffffffu : ((uint32_t(1) << highBits) - 1);
    magnitude.back() &= highMask;
    if (negative) {
        uint64_t carry = 1;
        for (std::size_t word = 0; word < words; ++word) {
            const uint64_t next = static_cast<uint64_t>(~magnitude.at(word)) + carry;
            magnitude.at(word) = static_cast<uint32_t>(next);
            carry = next >> 32;
        }
        magnitude.back() &= highMask;
    }
    CfgData result(width);
    result.data = magnitude;
    return result;
}

bool TramDesign::sameCfgData(const CfgData& lhs, const CfgData& rhs) {
    if (lhs.len != rhs.len) {
        return false;
    }
    const std::size_t words = static_cast<std::size_t>((lhs.len + 31) / 32);
    for (std::size_t index = 0; index < words; ++index) {
        const uint32_t left = index < lhs.data.size() ? lhs.data.at(index) : 0;
        const uint32_t right = index < rhs.data.size() ? rhs.data.at(index) : 0;
        if (left != right) {
            return false;
        }
    }
    return true;
}

void TramDesign::claim(
    std::map<int, std::map<int, FieldClaim>>& claims,
    int nodeId,
    int lsb,
    const CfgData& data,
    const std::string& owner
) {
    auto existing = claims[nodeId].find(lsb);
    if (existing != claims[nodeId].end()) {
        if (!sameCfgData(existing->second.data, data)) {
            throw FabricError(
                owner + " has a conflicting native field with " + existing->second.owner
            );
        }
        return;
    }
    FieldClaim field;
    field.data = data;
    field.owner = owner;
    claims[nodeId][lsb] = field;
}

std::vector<CfgDataPacket> TramDesign::lowerMapping(const json& mapping) const {
    requireObject(mapping, "mapping package");
    const std::set<std::string> expected = {
        "schema", "fabric", "ii", "contexts", "decisions", "io", "provenance"
    };
    if (keys(mapping) != expected) {
        throw FabricError("mapping package keys must be exactly schema, fabric, ii, contexts, decisions, io, provenance");
    }
    if (requireString(mapping.at("schema"), "schema") != "cgra-mapping/1") {
        throw FabricError("unsupported mapping schema");
    }
    const std::string fabric = requireString(mapping.at("fabric"), "fabric");
    if (fabric != _fingerprint) {
        throw FabricError("mapping fabric " + fabric + " does not match TramDesign " + _fingerprint);
    }
    const int ii = requireInteger(mapping.at("ii"), "ii", 1);
    const int contexts = requireInteger(mapping.at("contexts"), "contexts", 1);
    if (contexts != 1) {
        throw FabricError("mapping context capacity does not match TramDesign capacity 1");
    }
    if (ii > contexts) {
        throw FabricError("mapping ii exceeds declared context capacity");
    }
    const json& provenance = mapping.at("provenance");
    requireObject(provenance, "provenance");
    if (keys(provenance) != std::set<std::string>({"generator", "dfg"})) {
        throw FabricError("provenance must contain exactly generator and dfg");
    }
    if (requireString(provenance.at("generator"), "provenance.generator") != "Grail.emit_mapping/1") {
        throw FabricError("provenance.generator must be Grail.emit_mapping/1");
    }
    requireString(provenance.at("dfg"), "provenance.dfg");

    const json& decisions = mapping.at("decisions");
    requireArray(decisions, "decisions");
    std::set<std::string> seen;
    std::map<int, std::map<int, FieldClaim>> claims;
    std::map<int, std::string> operations;
    std::map<int, int> operationTimes;
    std::map<int, std::set<int>> configuredOperands;
    std::map<int, std::map<int, int>> operandArrivals;

    for (std::size_t index = 0; index < decisions.size(); ++index) {
        const json& decision = decisions.at(index);
        const std::string where = "decisions[" + std::to_string(index) + "]";
        requireObject(decision, where);
        const std::set<std::string> decisionKeys = keys(decision);
        const std::set<std::string> baseKeys = {"node", "instance", "template", "time"};
        std::set<std::string> bindKeys = baseKeys;
        bindKeys.insert("binds");
        if (decisionKeys != baseKeys && decisionKeys != bindKeys) {
            throw FabricError(where + " has unsupported or missing fields");
        }
        if (!seen.insert(decision.dump()).second) {
            throw FabricError(where + " duplicates a committed decision");
        }
        requireString(decision.at("node"), where + ".node");
        const std::string instanceId = requireString(decision.at("instance"), where + ".instance");
        const std::string templateId = requireString(decision.at("template"), where + ".template");
        const int time = requireInteger(decision.at("time"), where + ".time", 0);
        auto instance = _instances.find(instanceId);
        if (instance == _instances.end()) {
            throw FabricError("mapping decision names unknown instance " + instanceId);
        }
        auto templateEntry = instance->second.templates.find(templateId);
        if (templateEntry == instance->second.templates.end()) {
            throw FabricError("instance " + instanceId + " has no template " + templateId);
        }
        const TemplateRuntime& runtime = templateEntry->second;
        std::map<std::string, std::string> parsedBinds;
        auto rawBinds = decision.find("binds");
        if (rawBinds != decision.end()) {
            requireObject(*rawBinds, where + ".binds");
            for (auto bind = rawBinds->begin(); bind != rawBinds->end(); ++bind) {
                if (runtime.immediateBinds.count(bind.key()) == 0) {
                    throw FabricError(
                        instanceId + "." + templateId + " does not declare bind " + bind.key()
                    );
                }
                if (!bind.value().is_string()) {
                    throw FabricError(where + ".binds." + bind.key() + " must be a decimal string");
                }
                const std::string value = bind.value().get<std::string>();
                decimalCfgData(value, _adg->bitWidth(), where + ".binds." + bind.key());
                parsedBinds[bind.key()] = value;
            }
        }
        if (parsedBinds.size() != runtime.immediateBinds.size()) {
            throw FabricError(
                instanceId + "." + templateId + " requires binds for every declared immediate"
            );
        }

        if (runtime.kind == AluTemplate) {
            if (operations.count(runtime.nodeId)) {
                throw FabricError("GPE " + std::to_string(runtime.nodeId) + " has multiple execution decisions");
            }
            operations[runtime.nodeId] = runtime.operation;
            operationTimes[runtime.nodeId] = time;
            ADGNode* node = _adg->node(runtime.nodeId);
            const CfgDataLoc operationLocation = node->configInfo(runtime.nativeId);
            claim(
                claims,
                runtime.nodeId,
                operationLocation.low,
                CfgData(
                    operationLocation.high - operationLocation.low + 1,
                    static_cast<uint32_t>(Operations::OPC(runtime.operation))
                ),
                instanceId + "." + templateId
            );
            for (const auto& bind : parsedBinds) {
                const std::string prefix = "const_operand";
                const int operand = std::stoi(bind.first.substr(prefix.size()));
                const OperandNative& native = _gpeOperands.at(runtime.nodeId).at(operand);
                const CfgDataLoc muxLocation = node->configInfo(native.muxId);
                claim(
                    claims,
                    runtime.nodeId,
                    muxLocation.low,
                    CfgData(muxLocation.high - muxLocation.low + 1, native.constSelect),
                    instanceId + "." + templateId
                );
                const auto delayLocation = node->configInfo().find(native.delayId);
                if (delayLocation != node->configInfo().end()) {
                    claim(
                        claims,
                        runtime.nodeId,
                        delayLocation->second.low,
                        CfgData(delayLocation->second.high - delayLocation->second.low + 1, 0),
                        instanceId + "." + templateId
                    );
                } else if (static_cast<GPENode*>(node)->maxDelay() != 0) {
                    throw FabricError(instanceId + "." + templateId + " has no native delay field");
                }
                const CfgDataLoc constantLocation = node->configInfo(native.constId);
                claim(
                    claims,
                    runtime.nodeId,
                    constantLocation.low,
                    decimalCfgData(
                        bind.second,
                        constantLocation.high - constantLocation.low + 1,
                        where + ".binds." + bind.first
                    ),
                    instanceId + "." + templateId
                );
                configuredOperands[runtime.nodeId].insert(operand);
            }
        } else if (runtime.kind == OperandTemplate) {
            ADGNode* node = _adg->node(runtime.nodeId);
            const CfgDataLoc muxLocation = node->configInfo(runtime.muxId);
            claim(
                claims,
                runtime.nodeId,
                muxLocation.low,
                CfgData(muxLocation.high - muxLocation.low + 1, runtime.muxSelect),
                instanceId + "." + templateId
            );
            const auto delayLocation = node->configInfo().find(runtime.delayId);
            if (delayLocation != node->configInfo().end()) {
                claim(
                    claims,
                    runtime.nodeId,
                    delayLocation->second.low,
                    CfgData(
                        delayLocation->second.high - delayLocation->second.low + 1,
                        runtime.delay
                    ),
                    instanceId + "." + templateId
                );
            } else if (
                runtime.delay != 0 || static_cast<GPENode*>(node)->maxDelay() != 0
            ) {
                throw FabricError(instanceId + "." + templateId + " has no native delay field");
            }
            auto previous = operandArrivals[runtime.nodeId].find(runtime.operand);
            const int arrival = time + runtime.delay;
            if (previous != operandArrivals[runtime.nodeId].end() && previous->second != arrival) {
                throw FabricError("GPE operand has conflicting absolute arrival times");
            }
            operandArrivals[runtime.nodeId][runtime.operand] = arrival;
            configuredOperands[runtime.nodeId].insert(runtime.operand);
        } else if (runtime.kind == SwitchTemplate && runtime.muxId >= 0) {
            ADGNode* node = _adg->node(runtime.nodeId);
            const CfgDataLoc muxLocation = node->configInfo(runtime.muxId);
            claim(
                claims,
                runtime.nodeId,
                muxLocation.low,
                CfgData(muxLocation.high - muxLocation.low + 1, runtime.muxSelect),
                instanceId + "." + templateId
            );
        }
    }

    for (const auto& operation : operations) {
        const int nodeId = operation.first;
        const int operands = Operations::numOperands(operation.second);
        for (int operand = 0; operand < operands; ++operand) {
            if (configuredOperands[nodeId].count(operand) == 0) {
                throw FabricError(
                    "GPE " + std::to_string(nodeId) + " operand " +
                    std::to_string(operand) + " is not configured"
                );
            }
            auto arrival = operandArrivals[nodeId].find(operand);
            if (arrival != operandArrivals[nodeId].end() && arrival->second != operationTimes[nodeId]) {
                throw FabricError(
                    "GPE " + std::to_string(nodeId) + " operand " +
                    std::to_string(operand) + " arrives at the wrong absolute time"
                );
            }
        }
        for (int operand : configuredOperands[nodeId]) {
            if (operand >= operands) {
                throw FabricError(
                    "GPE " + std::to_string(nodeId) + " configures unused operand " +
                    std::to_string(operand)
                );
            }
        }
    }
    for (const auto& configured : configuredOperands) {
        if (operations.count(configured.first) == 0) {
            throw FabricError("GPE operand route has no execution decision");
        }
    }

    const json& io = mapping.at("io");
    requireArray(io, "io");
    for (std::size_t index = 0; index < io.size(); ++index) {
        const json& entry = io.at(index);
        const std::string where = "io[" + std::to_string(index) + "]";
        requireObject(entry, where);
        if (keys(entry) != std::set<std::string>({"node", "instance", "time", "direction"})) {
            throw FabricError(where + " must be an input/output object");
        }
        requireString(entry.at("node"), where + ".node");
        const std::string instanceId = requireString(entry.at("instance"), where + ".instance");
        requireInteger(entry.at("time"), where + ".time", 0);
        const std::string direction = requireString(entry.at("direction"), where + ".direction");
        if (direction != "input" && direction != "output") {
            throw FabricError(where + ".direction must be input or output");
        }
        auto instance = _instances.find(instanceId);
        if (instance == _instances.end() || instance->second.ioDirection != direction) {
            throw FabricError("I/O node targets non-" + direction + " pad " + instanceId);
        }
    }

    std::vector<CfgDataPacket> packets;
    for (const auto& nodeClaims : claims) {
        std::map<int, CfgData> fields;
        for (const auto& field : nodeClaims.second) {
            fields[field.first] = field.second.data;
        }
        Configuration::packNodeCfgData(_adg, _adg->node(nodeClaims.first), fields, packets);
    }
    std::sort(packets.begin(), packets.end(), [](const CfgDataPacket& lhs, const CfgDataPacket& rhs) {
        return lhs.addr < rhs.addr;
    });
    return packets;
}

std::vector<CfgDataPacket> TramDesign::lowerMapping(const std::string& filename) const {
    return lowerMapping(readJson(filename, "mapping"));
}

void TramDesign::writeConfiguration(
    const json& mapping,
    const std::string& filename
) const {
    const std::vector<CfgDataPacket> packets = lowerMapping(mapping);
    std::ofstream output(filename);
    if (!output) {
        throw FabricError("cannot open configuration output: " + filename);
    }
    Configuration::dumpCfgData(_adg, packets, output);
}

void TramDesign::writeConfiguration(
    const std::string& mappingFilename,
    const std::string& filename
) const {
    writeConfiguration(readJson(mappingFilename, "mapping"), filename);
}
