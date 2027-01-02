/*
 * Copyright (c) 2026 Iryont
 * SPDX-License-Identifier: MIT
 */

#include "shader.h"
#include "pipelinestate.h"
#include <shaders/commontext.h>

#include <cmath>
#include <format>

// translates the byte code of the shaders of Direct3D 8 and 9 into HLSL,
// every instruction becomes an assignment of four components with the mask of its destination,
// the registers keep the names of the assembly language

// a source or a destination of an instruction
struct Operand
{
    uint type; // of D3DSHADER_PARAM_REGISTER_TYPE
    uint index;
    DWORD token;
    std::string relative; // register which is added to the index
};

class ShaderTranslator
{
public:
    ShaderTranslator(const DWORD* function, ShaderInfo& info) : m_function(function), m_token(function + 1), m_vertex((*function & 0xffff0000) == 0xfffe0000), m_info(info) { m_info.version = *function & 0xffff; }

    void addInput(uint number, const VertexInput& input);
    std::string translate();

private:
    uint getOperandCount(DWORD opcode) const;
    Operand readOperand();
    std::string getRegister(const Operand& operand) const;
    // returns the value of an operand with its modifiers
    std::string getSource(const Operand& operand) const;
    void write(const Operand& destination, std::string_view value);
    void writeLine(std::string_view line);
    void translateDefinition(DWORD opcode);
    void translateDeclaration();
    // returns whether the instruction was one which only controls the others
    bool translateControl(DWORD opcode, DWORD instruction, const std::vector<Operand>& operands);
    // returns the value which an instruction calculates
    std::string translateValue(DWORD opcode, const std::vector<Operand>& operands) const;
    std::string translateTexture(DWORD opcode, DWORD instruction, const std::vector<Operand>& operands);
    std::string sample(uint sampler, std::string_view coordinates, std::string_view method = "Sample", std::string_view rest = "");
    std::string createSource() const;
    bool isVersion1() const { return m_info.version < 0x200; }
    bool isVersion3() const { return m_info.version >= 0x300; }

    const DWORD* m_function;
    const DWORD* m_token;
    bool m_vertex;
    ShaderInfo& m_info;
    std::string m_labels; // declarations of the functions which follow the main one
    std::string m_body;
    std::string m_inputs; // members of the input of a vertex shader
    std::string m_start; // statements before the first instruction
    std::string m_end; // statements after the last one
    std::array<DWORD, 16> m_samplerTypes = {}; // of D3DSAMPLER_TEXTURE_TYPE
    uint m_matrixRow = 0; // of the matrix which instructions like texm3x3pad fill
    std::string m_predicate;
    uint m_writtenTargets = 0; // a bit for each
    uint m_usedCoordinates = 0;
    bool m_writesDepth = false;
};

// returns the place of a value on its way between the shaders, texture coordinates come first and colors after them
static uint getVarying(uint usage, uint index)
{
    if(usage == D3DDECLUSAGE_TEXCOORD)
        return index;
    if(usage == D3DDECLUSAGE_COLOR && index < 2)
        return VARYING_COLOR + index;

    // the last place is for values which hardly any game has
    static constexpr uint8 PLACES[] = {18, 23, 23, 19, 23, 23, 20, 21, 23, 18, 23, VARYING_FOG, 23, 23};
    return PLACES[usage];
}

// returns the components of a source in the order which it asks for
static std::string getSwizzle(const Operand& operand)
{
    std::string swizzle = ".";
    for(uint i = 0; i < 4; i++)
        swizzle += "xyzw"[operand.token >> (D3DVS_SWIZZLE_SHIFT + 2 * i) & 3];

    return swizzle;
}

static std::string getMask(const Operand& operand)
{
    std::string mask;
    for(uint i = 0; i < 4; i++) {
        if(operand.token >> (16 + i) & 1)
            mask += "xyzw"[i];
    }

    return mask;
}

static const char* getComparison(DWORD instruction)
{
    static constexpr const char* NAMES[] = {"", ">", "==", ">=", "<", "!=", "<=", ""};
    return NAMES[instruction >> D3DSP_OPCODESPECIFICCONTROL_SHIFT & 7];
}

std::string shader::translate(const DWORD* function, ShaderInfo& info, const InputList& inputs)
{
    ShaderTranslator translator(function, info);
    for(const auto& [number, input] : inputs)
        translator.addInput(number, input);

    return translator.translate();
}

void ShaderTranslator::addInput(uint number, const VertexInput& input)
{
    m_inputs += std::format("    float4 v{} : {}{};\n", number, SEMANTIC_NAMES[input.usage], input.index);
    m_start += std::format("    v[{0}] = scaleinput(input.v{0}, {1});\n", number, m_info.inputs.size());
    m_info.inputs.push_back(input);
}

std::string ShaderTranslator::translate()
{
    size_t previous = 0;
    while(*m_token != D3DVS_END()) {
        const DWORD instruction = *m_token++;
        const DWORD opcode = instruction & D3DSI_OPCODE_MASK;
        if(opcode == D3DSIO_COMMENT) {
            m_token += (instruction & D3DSI_COMMENTSIZE_MASK) >> D3DSI_COMMENTSIZE_SHIFT;
            continue;
        }

        if(opcode == D3DSIO_DCL) {
            translateDeclaration();
            continue;
        }

        if(opcode == D3DSIO_DEF || opcode == D3DSIO_DEFI || opcode == D3DSIO_DEFB) {
            translateDefinition(opcode);
            continue;
        }

        // since the second version an instruction stores its length
        std::vector<Operand> operands;
        const DWORD* const end = m_token + (isVersion1() ? getOperandCount(opcode) : instruction >> D3DSI_INSTLENGTH_SHIFT & 0xf);
        while(m_token < end)
            operands.push_back(readOperand());

        m_predicate.clear();
        if(instruction & D3DSHADER_INSTRUCTION_PREDICATED && operands.size() > 1) {
            m_predicate = getSource(operands[1]);
            operands.erase(operands.begin() + 1);
        }

        if(translateControl(opcode, instruction, operands))
            continue;

        const bool isTexture =
            opcode == D3DSIO_TEXLDD ||
            opcode == D3DSIO_TEXLDL ||
            opcode == D3DSIO_BEM ||
            (opcode >= D3DSIO_TEXCOORD && opcode <= D3DSIO_TEXM3x3VSPEC) ||
            (opcode >= D3DSIO_TEXREG2RGB && opcode <= D3DSIO_TEXDEPTH);

        const std::string value = isTexture ? translateTexture(opcode, instruction, operands) : translateValue(opcode, operands);
        if(instruction & D3DSI_COISSUE) {
            // both instructions read their sources before either writes its result
            m_body.insert(previous, std::format("    {{ float4 paired = {};\n", value));
            write(operands[0], "paired");
            writeLine("}");
        } else if(!value.empty()) {
            previous = m_body.size();
            write(operands[0], value);
        }
    }

    m_info.function.assign(m_function, m_token + 1);
    return createSource();
}

uint ShaderTranslator::getOperandCount(DWORD opcode) const
{
    switch(opcode) {
        case D3DSIO_NOP:
        case D3DSIO_PHASE:
            return 0;
        case D3DSIO_TEXKILL:
        case D3DSIO_TEXDEPTH:
            return 1;
        case D3DSIO_TEXCOORD:
        case D3DSIO_TEX:
            return m_info.version >= 0x104 ? 2 : 1;
        case D3DSIO_ADD:
        case D3DSIO_SUB:
        case D3DSIO_MUL:
        case D3DSIO_DP3:
        case D3DSIO_DP4:
        case D3DSIO_MIN:
        case D3DSIO_MAX:
        case D3DSIO_SLT:
        case D3DSIO_SGE:
        case D3DSIO_DST:
        case D3DSIO_M4x4:
        case D3DSIO_M4x3:
        case D3DSIO_M3x4:
        case D3DSIO_M3x3:
        case D3DSIO_M3x2:
        case D3DSIO_TEXM3x3SPEC:
        case D3DSIO_BEM:
            return 3;
        case D3DSIO_MAD:
        case D3DSIO_LRP:
        case D3DSIO_CND:
        case D3DSIO_CMP:
            return 4;
        default:
            return 2;
    }
}

Operand ShaderTranslator::readOperand()
{
    const DWORD token = *m_token++;

    Operand operand = {
        .type = (token & D3DSP_REGTYPE_MASK) >> D3DSP_REGTYPE_SHIFT | (token & D3DSP_REGTYPE_MASK2) >> D3DSP_REGTYPE_SHIFT2,
        .index = token & D3DSP_REGNUM_MASK,
        .token = token,
    };

    if(token & D3DVS_ADDRMODE_RELATIVE) {
        // the first version has a single address register
        operand.relative = "a0.x";
        if(!isVersion1()) {
            const DWORD address = *m_token++;
            operand.relative = (address & D3DSP_REGTYPE_MASK) >> D3DSP_REGTYPE_SHIFT == (D3DSPR_LOOP & 7) ? "aL" : std::format("a0.{}", "xyzw"[address >> D3DVS_SWIZZLE_SHIFT & 3]);
        }
    }

    if(!m_vertex && operand.type == D3DSPR_TEXTURE)
        m_usedCoordinates |= 1 << operand.index;

    return operand;
}

std::string ShaderTranslator::getRegister(const Operand& operand) const
{
    const std::string index = operand.relative.empty() ? std::to_string(operand.index) : std::format("{} + {}", operand.relative, operand.index);
    switch(operand.type) {
        case D3DSPR_TEMP:
            return "r" + index;
        case D3DSPR_INPUT:
            return std::format("v[{}]", index);
        case D3DSPR_CONST:
            return std::format("c[{}]", index);
        case D3DSPR_ADDR: // pixel shaders have the texture coordinates under the same number
            return m_vertex ? "a0" : std::format("t[{}]", index);
        case D3DSPR_RASTOUT:
            return operand.index == 0 ? "oPos" : operand.index == 1 ? "oFog" : "oPts";
        case D3DSPR_ATTROUT:
            return std::format("o.varyings[{}]", getVarying(D3DDECLUSAGE_COLOR, operand.index));
        case D3DSPR_TEXCRDOUT: // the third version has all of its outputs under the same number
            return std::format("{}[{}]", isVersion3() ? "outputs" : "o.varyings", index);
        case D3DSPR_CONSTINT:
            return std::format("numbers.integers[{}]", index);
        case D3DSPR_COLOROUT:
            return std::format("oC[{}]", index);
        case D3DSPR_DEPTHOUT:
            return "oDepth";
        case D3DSPR_CONSTBOOL:
            return std::format("numbers.booleans[{}]", index);
        case D3DSPR_LOOP:
            return "aL";
        case D3DSPR_MISCTYPE:
            return operand.index == 0 ? "vPos" : "vFace";
        case D3DSPR_LABEL:
            return std::format("label{}", index);
        case D3DSPR_PREDICATE:
            return "p0";
        default:
            return index;
    }
}

std::string ShaderTranslator::getSource(const Operand& operand) const
{
    const std::string value = getRegister(operand) + (operand.type == D3DSPR_LOOP ? ".xxxx" : getSwizzle(operand));
    switch(operand.token & D3DSP_SRCMOD_MASK) {
        case D3DSPSM_NEG:
            return std::format("(-{})", value);
        case D3DSPSM_BIAS:
            return std::format("({} - 0.5)", value);
        case D3DSPSM_BIASNEG:
            return std::format("(0.5 - {})", value);
        case D3DSPSM_SIGN:
            return std::format("({} * 2.0 - 1.0)", value);
        case D3DSPSM_SIGNNEG:
            return std::format("(1.0 - {} * 2.0)", value);
        case D3DSPSM_COMP:
            return std::format("(1.0 - {})", value);
        case D3DSPSM_X2:
            return std::format("({} * 2.0)", value);
        case D3DSPSM_X2NEG:
            return std::format("({} * -2.0)", value);
        case D3DSPSM_DZ:
            return std::format("({0} / {0}.z)", value);
        case D3DSPSM_DW:
            return std::format("({0} / {0}.w)", value);
        case D3DSPSM_ABS:
            return std::format("abs({})", value);
        case D3DSPSM_ABSNEG:
            return std::format("(-abs({}))", value);
        case D3DSPSM_NOT:
            return std::format("(!{})", value);
        default:
            return value;
    }
}

void ShaderTranslator::write(const Operand& destination, std::string_view value)
{
    // the result can be multiplied by a power of two, whose exponent is a signed number of 4 bits
    std::string result = std::format("({})", value);
    const int exponent = (destination.token & D3DSP_DSTSHIFT_MASK) >> D3DSP_DSTSHIFT_SHIFT;
    if(exponent)
        result = std::format("({} * {})", result, std::exp2(static_cast<float>(exponent < 8 ? exponent : exponent - 16)));
    if(destination.token & D3DSPDM_SATURATE)
        result = "saturate" + result;

    const std::string mask = "." + getMask(destination);
    const std::string target = getRegister(destination) + mask;
    if(m_predicate.empty())
        writeLine(std::format("{} = {}{};", target, result, mask));
    else
        writeLine(std::format("{0} = {1}{2} ? {3}{2} : {0};", target, m_predicate, mask, result));

    if(destination.type == D3DSPR_COLOROUT)
        m_writtenTargets |= 1 << destination.index;

    m_writesDepth |= destination.type == D3DSPR_DEPTHOUT;
}

void ShaderTranslator::writeLine(std::string_view line)
{
    m_body += std::format("    {}\n", line);
}

void ShaderTranslator::translateDefinition(DWORD opcode)
{
    const uint index = *m_token++ & D3DSP_REGNUM_MASK;
    if(opcode == D3DSIO_DEF)
        m_info.floats.emplace_back(index, *reinterpret_cast<const float4*>(m_token));
    else if(opcode == D3DSIO_DEFI)
        m_info.integers.emplace_back(index, *reinterpret_cast<const int4*>(m_token));
    else
        m_info.booleans.emplace_back(index, *m_token);

    m_token += opcode == D3DSIO_DEFB ? 1 : 4;
}

void ShaderTranslator::translateDeclaration()
{
    const DWORD token = *m_token++;
    const Operand operand = readOperand();
    const uint usage = token & D3DSP_DCL_USAGE_MASK;
    const uint index = (token & D3DSP_DCL_USAGEINDEX_MASK) >> D3DSP_DCL_USAGEINDEX_SHIFT;
    const std::string mask = "." + getMask(operand);

    if(operand.type == D3DSPR_SAMPLER)
        m_samplerTypes[operand.index] = token & D3DSP_TEXTURETYPE_MASK;
    else if(m_vertex && operand.type == D3DSPR_INPUT)
        addInput(operand.index, {static_cast<uint8>(usage), static_cast<uint8>(index)});
    else if(m_vertex) {
        const std::string target = usage == D3DDECLUSAGE_POSITION && !index ? "oPos" : usage == D3DDECLUSAGE_PSIZE ? "oPts" : usage == D3DDECLUSAGE_FOG ? "oFog" : std::format("o.varyings[{}]", getVarying(usage, index));
        m_end += std::format("    {0}{1} = outputs[{2}]{1};\n", target, mask, operand.index);
    } else if(isVersion3() && operand.type == D3DSPR_INPUT) {
        const std::string value = usage == D3DDECLUSAGE_COLOR && index < 2 ? std::format("getcolor(input, {})", index) : usage == D3DDECLUSAGE_TEXCOORD ? std::format("getcoordinates(input, {})", index) : std::format("input.varyings[{}]", getVarying(usage, index));
        m_start += std::format("    v[{}]{} = {}{};\n", operand.index, mask, value, mask);
    }
}

bool ShaderTranslator::translateControl(DWORD opcode, DWORD instruction, const std::vector<Operand>& operands)
{
    // conditions only look at the first component
    const auto get = [&](uint i) { return getSource(operands[i]) + ".x"; };
    switch(opcode) {
        case D3DSIO_NOP:
        case D3DSIO_PHASE:
            break;
        case D3DSIO_IF:
            writeLine(std::format("if({}) {{", get(0)));
            break;
        case D3DSIO_IFC:
            writeLine(std::format("if({} {} {}) {{", get(0), getComparison(instruction), get(1)));
            break;
        case D3DSIO_ELSE:
            writeLine("} else {");
            break;
        case D3DSIO_ENDIF:
        case D3DSIO_ENDREP:
            writeLine("}");
            break;
        case D3DSIO_REP:
            writeLine(std::format("for(int i = 0; i < {}; i++) {{", get(0)));
            break;
        case D3DSIO_LOOP:
            writeLine(std::format("{{ int outer = aL; int3 range = {}.xyz; aL = range.y; for(int i = 0; i < range.x; i++) {{", getRegister(operands[1])));
            break;
        case D3DSIO_ENDLOOP:
            writeLine("aL += range.z; } aL = outer; }");
            break;
        case D3DSIO_BREAK:
            writeLine("break;");
            break;
        case D3DSIO_BREAKC:
            writeLine(std::format("if({} {} {}) break;", get(0), getComparison(instruction), get(1)));
            break;
        case D3DSIO_BREAKP:
            writeLine(std::format("if({}) break;", get(0)));
            break;
        case D3DSIO_CALL:
            writeLine(std::format("{}();", getRegister(operands[0])));
            break;
        case D3DSIO_CALLNZ:
            writeLine(std::format("if({}) {}();", get(1), getRegister(operands[0])));
            break;
        case D3DSIO_LABEL:
            // everything up to the end belongs to the function of the label
            m_labels += std::format("void {}();\n", getRegister(operands[0]));
            m_body += std::format("}}\n\nvoid {}() {{\n", getRegister(operands[0]));
            break;
        case D3DSIO_RET:
            writeLine("return;");
            break;
        case D3DSIO_SETP:
            writeLine(std::format("p0.{0} = ({1} {2} {3}).{0};", getMask(operands[0]), getSource(operands[1]), getComparison(instruction), getSource(operands[2])));
            break;
        case D3DSIO_TEXKILL:
            writeLine(std::format("if(any({}.{} < 0.0)) discard;", getRegister(operands[0]), isVersion1() ? "xyz" : getMask(operands[0])));
            break;
        default:
            return false;
    }

    return true;
}

std::string ShaderTranslator::translateValue(DWORD opcode, const std::vector<Operand>& operands) const
{
    const std::string a = operands.size() > 1 ? getSource(operands[1]) : "";
    const std::string b = operands.size() > 2 ? getSource(operands[2]) : "";
    const std::string c = operands.size() > 3 ? getSource(operands[3]) : "";

    // multiplies a vector with a matrix whose rows are in registers which follow each other
    const auto multiply = [&](std::string_view mask, uint rows) {
        std::string value = "float4(";
        for(uint i = 0; i < 4; i++) {
            Operand row = operands[2];
            row.index += i;
            value += (i ? ", " : "") + (i < rows ? std::format("dot({}.{}, {}.{})", a, mask, getSource(row), mask) : "0.0");
        }

        return value + ")";
    };

    switch(opcode) {
        case D3DSIO_MOV:
            // the first version rounds an address down
            return m_vertex && operands[0].type == D3DSPR_ADDR ? std::format("int4(floor({}))", a) : a;
        case D3DSIO_MOVA:
            return std::format("int4(round({}))", a);
        case D3DSIO_ADD:
            return std::format("{} + {}", a, b);
        case D3DSIO_SUB:
            return std::format("{} - {}", a, b);
        case D3DSIO_MUL:
            return std::format("{} * {}", a, b);
        case D3DSIO_MAD:
            return std::format("{} * {} + {}", a, b, c);
        case D3DSIO_RCP:
            return std::format("rcp4({}.x)", a);
        case D3DSIO_RSQ:
            return std::format("rsq4({}.x)", a);
        case D3DSIO_DP3:
            return std::format("dot({}.xyz, {}.xyz).xxxx", a, b);
        case D3DSIO_DP4:
            return std::format("dot({}, {}).xxxx", a, b);
        case D3DSIO_DP2ADD:
            return std::format("(dot({}.xy, {}.xy) + {}.x).xxxx", a, b, c);
        case D3DSIO_MIN:
            return std::format("min({}, {})", a, b);
        case D3DSIO_MAX:
            return std::format("max({}, {})", a, b);
        case D3DSIO_SLT:
            return std::format("({} < {}) * 1.0", a, b);
        case D3DSIO_SGE:
            return std::format("({} >= {}) * 1.0", a, b);
        case D3DSIO_EXPP:
            if(isVersion1())
                return std::format("float4(exp2(floor({0}.x)), frac({0}.x), exp2({0}.x), 1.0)", a);

            [[fallthrough]];
        case D3DSIO_EXP:
            return std::format("exp2({}.x).xxxx", a);
        case D3DSIO_LOGP:
            if(isVersion1())
                return std::format("logp4({}.x)", a);

            [[fallthrough]];
        case D3DSIO_LOG:
            return std::format("log4({}.x)", a);
        case D3DSIO_LIT:
            return std::format("lit4({})", a);
        case D3DSIO_DST:
            return std::format("float4(1.0, {0}.y * {1}.y, {0}.z, {1}.w)", a, b);
        case D3DSIO_LRP:
            return std::format("lerp({}, {}, {})", c, b, a);
        case D3DSIO_FRC:
            return std::format("frac({})", a);
        case D3DSIO_M4x4:
            return multiply("xyzw", 4);
        case D3DSIO_M4x3:
            return multiply("xyzw", 3);
        case D3DSIO_M3x4:
            return multiply("xyz", 4);
        case D3DSIO_M3x3:
            return multiply("xyz", 3);
        case D3DSIO_M3x2:
            return multiply("xyz", 2);
        case D3DSIO_POW:
            return std::format("pow(abs({}.x), {}.x).xxxx", a, b);
        case D3DSIO_CRS:
            return std::format("float4(cross({}.xyz, {}.xyz), 0.0)", a, b);
        case D3DSIO_SGN:
            return std::format("sign({})", a);
        case D3DSIO_ABS:
            return std::format("abs({})", a);
        case D3DSIO_NRM:
            return std::format("{0} * rsq4(dot({0}.xyz, {0}.xyz))", a);
        case D3DSIO_SINCOS:
            return std::format("float4(cos({0}.x), sin({0}.x), 0.0, 0.0)", a);
        case D3DSIO_CND:
            // before version 1.4 the condition is always the alpha of the first register
            return std::format("{} > 0.5 ? {} : {}", m_info.version < 0x104 ? "r0.wwww" : a, b, c);
        case D3DSIO_CMP:
            return std::format("{} >= 0.0 ? {} : {}", a, b, c);
        case D3DSIO_DSX:
            return std::format("ddx({})", a);
        case D3DSIO_DSY:
            return std::format("ddy({})", a);
        default:
            return "";
    }
}

std::string ShaderTranslator::sample(uint sampler, std::string_view coordinates, std::string_view method, std::string_view rest)
{
    m_info.samplers |= 1 << sampler;

    // the first versions do not tell which kind of texture they expect
    const DWORD type = m_samplerTypes[sampler];
    if(type == D3DSTT_UNKNOWN)
        return std::format("gettexel({}, ({}).xyz)", sampler, coordinates);

    const std::string texel = std::format("{0}[{1}].{2}(samplers[{1}], ({3}).{4}{5})", type == D3DSTT_CUBE ? "cubes" : type == D3DSTT_VOLUME ? "volumes" : "planes", sampler, method, coordinates, type == D3DSTT_2D ? "xy" : "xyz", rest);
    return std::format("complete({}, {}, ({}).xyz)", m_vertex ? Renderer::VERTEX_SAMPLER + sampler : sampler, texel, coordinates);
}

std::string ShaderTranslator::translateTexture(DWORD opcode, DWORD instruction, const std::vector<Operand>& operands)
{
    // up to version 1.3 the number of the destination also is that of the texture and of its coordinates
    const uint i = operands[0].index;
    const std::string coordinates = std::format("coordinates[{}]", i);
    const std::string source = operands.size() > 1 ? getSource(operands[1]) : "";
    const auto writeRow = [&] { writeLine(std::format("rows[{}] = dot({}.xyz, {}.xyz);", m_matrixRow++, coordinates, source)); };

    switch(opcode) {
        case D3DSIO_TEXCOORD:
            return operands.size() == 1 ? std::format("float4(saturate({}.xyz), 1.0)", coordinates) : source;
        case D3DSIO_TEX: {
            if(isVersion1())
                return sample(i, operands.size() == 1 ? std::format("project({}, {})", coordinates, i) : source);

            const Operand& sampler = operands[2];
            const DWORD control = instruction & D3DSP_OPCODESPECIFICCONTROL_MASK;
            const std::string uvw = control == D3DSI_TEXLD_PROJECT ? std::format("{0} / {0}.w", source) : source;
            return (control == D3DSI_TEXLD_BIAS ? sample(sampler.index, uvw, "SampleBias", std::format(", {}.w", source)) : sample(sampler.index, uvw)) + getSwizzle(sampler);
        }

        case D3DSIO_TEXLDL:
            return sample(operands[2].index, source, "SampleLevel", std::format(", {}.w", source)) + getSwizzle(operands[2]);
        case D3DSIO_TEXLDD: {
            const char* const size = m_samplerTypes[operands[2].index] == D3DSTT_2D ? "xy" : "xyz";
            return sample(operands[2].index, source, "SampleGrad", std::format(", {}.{}, {}.{}", getSource(operands[3]), size, getSource(operands[4]), size)) + getSwizzle(operands[2]);
        }

        case D3DSIO_BEM:
            return std::format("float4({}.xy + bump({}, {}.xy), 0.0, 0.0)", source, i, getSource(operands[2]));
        case D3DSIO_TEXBEM:
        case D3DSIO_TEXBEML: {
            const std::string value = sample(i, std::format("project({0}, {1}) + float4(bump({1}, {2}.xy), 0.0, 0.0)", coordinates, i, source));
            return opcode == D3DSIO_TEXBEM ? value : std::format("{} * float4(luminance({}, {}.z).xxx, 1.0)", value, i, source);
        }

        case D3DSIO_TEXREG2AR:
            return sample(i, source + ".wxxx");
        case D3DSIO_TEXREG2GB:
            return sample(i, source + ".yzzz");
        case D3DSIO_TEXREG2RGB:
            return sample(i, source);
        case D3DSIO_TEXDP3:
            return std::format("dot({}.xyz, {}.xyz).xxxx", coordinates, source);
        case D3DSIO_TEXDP3TEX:
            return sample(i, std::format("float4(dot({}.xyz, {}.xyz), 0.0, 0.0, 0.0)", coordinates, source));
        case D3DSIO_TEXM3x2PAD:
        case D3DSIO_TEXM3x3PAD:
            writeRow();
            return "";
        case D3DSIO_TEXDEPTH:
            m_writesDepth = true;

            // the drivers give 0 for 0 / 0, although the documentation demands 1
            writeLine("oDepth = r5.x / r5.y;");
            return "";
        default:
            break;
    }

    // the last row of a matrix, what happens with the product depends on the instruction
    writeRow();
    m_matrixRow = 0;
    switch(opcode) {
        case D3DSIO_TEXM3x2TEX:
            return sample(i, "float4(rows.xy, 0.0, 0.0)");
        case D3DSIO_TEXM3x2DEPTH:
            m_writesDepth = true;
            writeLine("oDepth = rows.y ? rows.x / rows.y : 1.0;");
            return "";
        case D3DSIO_TEXM3x3TEX:
            return sample(i, "float4(rows, 0.0)");
        case D3DSIO_TEXM3x3SPEC:
            return sample(i, std::format("mirror({}.xyz, rows)", getSource(operands[2])));
        case D3DSIO_TEXM3x3VSPEC:
            return sample(i, std::format("mirror(float3(coordinates[{}].w, coordinates[{}].w, coordinates[{}].w), rows)", i - 2, i - 1, i));
        default:
            return "float4(rows, 1.0)";
    }
}

std::string ShaderTranslator::createSource() const
{
    const uint slot = m_vertex ? SLOT_VERTEX : SLOT_PIXEL;
    std::string source = std::string(COMMON_TEXT) + std::format("cbuffer FloatConstants : register(b{}) {{\n    float4 c[256];\n}};\n\ncbuffer NumberConstants : register(b{}) {{\n    ShaderNumbers numbers;\n}};\n\n", slot, slot + 1);
    source += std::format("{}\nvoid shader() {{\n{}}}\n\n", m_labels, m_body);
    if(m_vertex) {
        source += std::format("struct Input {{\n{}    uint id : SV_VertexID;\n}};\n\n", m_inputs);
        return source + std::format("Interpolants main(Input input) {{\n    startvertex();\n{}    shader();\n{}    return endvertex(input.id, {});\n}}\n", m_start, m_end, !isVersion3());
    }

    // a target which the shader does not write to keeps its image
    std::string targets = "    float4 color0 : SV_Target0;\n", values = std::format("finishpixel(input, {})", isVersion1() ? "r0" : "oC[0]");
    for(uint i = 1; i < 4; i++) {
        if(m_writtenTargets >> i & 1) {
            targets += std::format("    float4 color{0} : SV_Target{0};\n", i);
            values += std::format(", oC[{}]", i);
        }
    }

    source += std::format("struct Output {{\n{}{}}};\n\n", targets, m_writesDepth ? "    float depth : SV_Depth;\n" : "");
    source += std::format("Output main(Interpolants input, bool front : SV_IsFrontFace) {{\n    startpixel(input, front);\n{}", m_start);

    // it takes a third longer to compile a shader with all of them
    for(uint i = 0; i < 8; i++) {
        if(m_usedCoordinates >> i & 1)
            source += std::format("    t[{0}] = coordinates[{0}] = getcoordinates(input, {0});\n", i);
    }

    source += "    shader();\n\n";
    return source + std::format("    Output output = {{{}{}}};\n    return output;\n}}\n", values, m_writesDepth ? ", saturate(oDepth.x)" : "");
}
