#include "instructions.h"
#include "cpu.h"

instruction instructions[0x100] = {
    [0x00] = {IN_NOP, AM_IMP},

    [0X05] = {IN_DEC, AM_R, RT_B},

    [0x0E] = {IN_LD, AM_R_D8, RT_C},

    [0xAF] = {IN_XOR, AM_R, RT_A},

    [0xC3] = {IN_JP, AM_D16},

    [0xF3] = {IN_DI}
};

instruction *instruction_by_opcode(u8 opcode) {
    return &instructions[opcode];
}

char *inst_lookup[] = {
    [IN_NONE] = "<NONE>",
    [IN_NOP]  = "NOP",
    [IN_LD]   = "LD",
    [IN_INC]  = "INC",
    [IN_DEC]  = "DEC",
    [IN_RLCA] = "RLCA",
    [IN_ADD]  = "ADD",
    [IN_RRCA] = "RRCA",
    [IN_STOP] = "STOP",
    [IN_RLA]  = "RLA",
    [IN_JR]   = "JR",
    [IN_RRA]  = "RRA",
    [IN_DAA]  = "DAA",
    [IN_CPL]  = "CPL",
    [IN_SCF]  = "SCF",
    [IN_CCF]  = "CCF",
    [IN_HALT] = "HALT",
    [IN_ADC]  = "ADC",
    [IN_SUB]  = "SUB",
    [IN_SBC]  = "SBC",
    [IN_AND]  = "AND",
    [IN_XOR]  = "XOR",
    [IN_OR]   = "OR",
    [IN_CP]   = "CP",
    [IN_POP]  = "POP",
    [IN_JP]   = "JP",
    [IN_PUSH] = "PUSH",
    [IN_RET]  = "RET",
    [IN_CB]   = "CB",
    [IN_CALL] = "CALL",
    [IN_RETI] = "RETI",
    [IN_LDH]  = "LDH",
    [IN_JPHL] = "JPHL",
    [IN_DI]   = "DI",
    [IN_EI]   = "EI",
    [IN_RST]  = "RST",
    [IN_ERR]  = "ERR",
    [IN_RLC]  = "RLC",
    [IN_RRC]  = "RRC",
    [IN_RL]   = "RL",
    [IN_RR]   = "RR",
    [IN_SLA]  = "SLA",
    [IN_SRA]  = "SRA",
    [IN_SWAP] = "SWAP",
    [IN_SRL]  = "SRL",
    [IN_BIT]  = "BIT",
    [IN_RES]  = "RES",
    [IN_SET]  = "SET"
};

char *inst_name(in_type t) {
    return inst_lookup[t];
}