#ifndef __TRAM_DESIGN_H__
#define __TRAM_DESIGN_H__

#include <map>
#include <memory>
#include <set>
#include <stdexcept>
#include <string>
#include <vector>

#include "ir/adg_ir.h"
#include "mapper/configuration.h"
#include "nlohmann/json.hpp"

class FabricError : public std::runtime_error
{
public:
    explicit FabricError(const std::string& message) : std::runtime_error(message) {}
};

class TramDesign
{
public:
    TramDesign(const std::string& adgFilename, const std::string& operationsFilename);

    const nlohmann::json& fabricDocument() const { return _fabric; }
    const std::string& fingerprint() const { return _fingerprint; }

    void writeFabric(const std::string& filename) const;
    std::vector<CfgDataPacket> lowerMapping(const nlohmann::json& mapping) const;
    std::vector<CfgDataPacket> lowerMapping(const std::string& filename) const;
    void writeConfiguration(
        const nlohmann::json& mapping,
        const std::string& filename
    ) const;
    void writeConfiguration(
        const std::string& mappingFilename,
        const std::string& filename
    ) const;

private:
    enum TemplateKind {
        AluTemplate,
        OperandTemplate,
        SwitchTemplate,
        InputPadTemplate,
        OutputPadTemplate
    };

    struct TemplateRuntime {
        TemplateKind kind;
        int nodeId = -1;
        int operand = -1;
        int nativeId = -1;
        int sourcePort = -1;
        int destinationPort = -1;
        int muxId = -1;
        int muxSelect = -1;
        int delayId = -1;
        int delay = 0;
        std::string operation;
        std::set<std::string> immediateBinds;
    };

    struct InstanceRuntime {
        std::string typeId;
        std::string ioDirection;
        std::map<std::string, TemplateRuntime> templates;
    };

    struct OperandNative {
        int muxId = -1;
        int delayId = -1;
        int constSelect = -1;
        int constId = -1;
        int feedbackSelect = -1;
        std::vector<int> physicalInputs;
        std::map<int, int> physicalSelect;
    };

    struct FieldClaim {
        CfgData data;
        std::string owner;
    };

    nlohmann::json _adgSource;
    nlohmann::json _operationsSource;
    std::unique_ptr<ADGIR> _adgIr;
    ADG* _adg = nullptr;
    nlohmann::json _fabric;
    std::string _fingerprint;
    std::map<std::string, InstanceRuntime> _instances;
    std::map<int, std::vector<OperandNative>> _gpeOperands;

    void composeFabric();
    void addGpe(
        const nlohmann::json& instance,
        const nlohmann::json& module,
        nlohmann::json& types,
        nlohmann::json& instances,
        std::map<std::string, std::set<std::string>>& nets
    );
    void addSwitch(
        const nlohmann::json& instance,
        const nlohmann::json& module,
        nlohmann::json& types,
        nlohmann::json& instances
    );

    std::string endpoint(int nodeId, const std::string& type, int port, bool source) const;
    static nlohmann::json readJson(const std::string& filename, const std::string& label);
    static std::string structuralFingerprint(const nlohmann::json& document);
    static CfgData decimalCfgData(
        const std::string& value,
        int width,
        const std::string& where
    );
    static bool sameCfgData(const CfgData& lhs, const CfgData& rhs);
    static void claim(
        std::map<int, std::map<int, FieldClaim>>& claims,
        int nodeId,
        int lsb,
        const CfgData& data,
        const std::string& owner
    );
};

#endif
