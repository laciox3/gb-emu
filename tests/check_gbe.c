#include <check.h>
#include <stdio.h>
#include <string.h>
#include "emu.h"
#include "cpu.h"
#include "cart.h"
#include "instructions.h"

extern cpu_context ctx;

/* Pomocnicza funkcja ładująca sztuczny ROM testowy do pamięci */
static void setup_test_cart(const u8 *code, size_t len) {
    const char *test_path = "test";
    FILE *f = fopen(test_path, "wb");
    ck_assert_ptr_nonnull(f);

    /* Game Boy cartridge header mieści się w zakresie 0x0100 - 0x014F,
     * a 32 KB (0x8000) pokrywa cały standardowy bank ROM 0. */
    u8 buffer[0x8000] = {0};
    if (code && len > 0) {
        memcpy(&buffer[0x100], code, len);
    }
    fwrite(buffer, 1, sizeof(buffer), f);
    fclose(f);

    bool loaded = cart_load((char *)test_path);
    ck_assert_int_eq(loaded, true);

    memset(&ctx, 0, sizeof(ctx));
    cpu_init();
}

/* ========================================================================= */
/* 1. Testy dekodera instrukcji (instruction_by_opcode)                      */
/* ========================================================================= */

START_TEST(test_opcode_00_nop) {
    instruction *inst = instruction_by_opcode(0x00);
    ck_assert_ptr_nonnull(inst);
    ck_assert_int_eq(inst->type, IN_NOP);
    ck_assert_int_eq(inst->mode, AM_IMP);
    ck_assert_int_eq(inst->reg_1, RT_NONE);
    ck_assert_int_eq(inst->reg_2, RT_NONE);
    ck_assert_int_eq(inst->cond, CT_NONE);
} END_TEST

START_TEST(test_opcode_05_dec_b) {
    instruction *inst = instruction_by_opcode(0x05);
    ck_assert_ptr_nonnull(inst);
    ck_assert_int_eq(inst->type, IN_DEC);
    ck_assert_int_eq(inst->mode, AM_R);
    ck_assert_int_eq(inst->reg_1, RT_B);
    ck_assert_int_eq(inst->reg_2, RT_NONE);
} END_TEST

START_TEST(test_opcode_0e_ld_c_d8) {
    instruction *inst = instruction_by_opcode(0x0E);
    ck_assert_ptr_nonnull(inst);
    ck_assert_int_eq(inst->type, IN_LD);
    ck_assert_int_eq(inst->mode, AM_R_D8);
    ck_assert_int_eq(inst->reg_1, RT_C);
    ck_assert_int_eq(inst->reg_2, RT_NONE);
} END_TEST

START_TEST(test_opcode_af_xor_a) {
    instruction *inst = instruction_by_opcode(0xAF);
    ck_assert_ptr_nonnull(inst);
    ck_assert_int_eq(inst->type, IN_XOR);
    ck_assert_int_eq(inst->mode, AM_R);
    ck_assert_int_eq(inst->reg_1, RT_A);
    ck_assert_int_eq(inst->reg_2, RT_NONE);
} END_TEST

START_TEST(test_opcode_c3_jp_d16) {
    instruction *inst = instruction_by_opcode(0xC3);
    ck_assert_ptr_nonnull(inst);
    ck_assert_int_eq(inst->type, IN_JP);
    ck_assert_int_eq(inst->mode, AM_D16);
    ck_assert_int_eq(inst->reg_1, RT_NONE);
    ck_assert_int_eq(inst->reg_2, RT_NONE);
} END_TEST

START_TEST(test_unimplemented_opcodes_return_null) {
    /* Opcodes, które nie są jeszcze zaimplementowane, powinny zwracać NULL */
    u8 unimplemented[] = {0x01, 0x02, 0x06, 0x10, 0x20, 0x76, 0xCB, 0xFF};
    for (size_t i = 0; i < sizeof(unimplemented); i++) {
        instruction *inst = instruction_by_opcode(unimplemented[i]);
        ck_assert_msg(inst == NULL, "Opcode 0x%02X should return NULL", unimplemented[i]);
    }
} END_TEST

/* ========================================================================= */
/* 2. Testy odczytu rejestrów CPU (cpu_read_reg)                             */
/* ========================================================================= */

START_TEST(test_cpu_read_reg_8bit) {
    memset(&ctx, 0, sizeof(ctx));
    ctx.regs.a = 0x11;
    ctx.regs.f = 0x22;
    ctx.regs.b = 0x33;
    ctx.regs.c = 0x44;
    ctx.regs.d = 0x55;
    ctx.regs.e = 0x66;
    ctx.regs.h = 0x77;
    ctx.regs.l = 0x88;

    ck_assert_uint_eq(cpu_read_reg(RT_A), 0x11);
    ck_assert_uint_eq(cpu_read_reg(RT_F), 0x22);
    ck_assert_uint_eq(cpu_read_reg(RT_B), 0x33);
    ck_assert_uint_eq(cpu_read_reg(RT_C), 0x44);
    ck_assert_uint_eq(cpu_read_reg(RT_D), 0x55);
    ck_assert_uint_eq(cpu_read_reg(RT_E), 0x66);
    ck_assert_uint_eq(cpu_read_reg(RT_H), 0x77);
    ck_assert_uint_eq(cpu_read_reg(RT_L), 0x88);
} END_TEST

START_TEST(test_cpu_read_reg_16bit) {
    memset(&ctx, 0, sizeof(ctx));
    ctx.regs.a = 0x12;
    ctx.regs.f = 0x34;
    ctx.regs.b = 0x56;
    ctx.regs.c = 0x78;
    ctx.regs.d = 0x9A;
    ctx.regs.e = 0xBC;
    ctx.regs.h = 0xDE;
    ctx.regs.l = 0xF0;

    ck_assert_uint_eq(cpu_read_reg(RT_AF), 0x1234);
    ck_assert_uint_eq(cpu_read_reg(RT_BC), 0x5678);
    ck_assert_uint_eq(cpu_read_reg(RT_DE), 0x9ABC);
    ck_assert_uint_eq(cpu_read_reg(RT_HL), 0xDEF0);
} END_TEST

START_TEST(test_cpu_read_reg_sp_pc) {
    memset(&ctx, 0, sizeof(ctx));
    ctx.regs.pc = 0x0150;
    ctx.regs.sp = 0xFFFE;

    ck_assert_uint_eq(cpu_read_reg(RT_PC), 0x0150);
    ck_assert_uint_eq(cpu_read_reg(RT_SP), 0xFFFE);
    ck_assert_uint_eq(cpu_read_reg(RT_NONE), 0);
} END_TEST

/* ========================================================================= */
/* 3. Testy pobierania i wykonywania instrukcji (cpu_step & fetch_data)      */
/* ========================================================================= */

START_TEST(test_step_nop) {
    u8 code[] = {0x00};
    setup_test_cart(code, sizeof(code));

    bool ok = cpu_step();
    ck_assert_int_eq(ok, true);
    ck_assert_uint_eq(ctx.cur_opcode, 0x00);
    ck_assert_ptr_nonnull(ctx.cur_inst);
    ck_assert_int_eq(ctx.cur_inst->type, IN_NOP);
    ck_assert_int_eq(ctx.cur_inst->mode, AM_IMP);
    ck_assert_uint_eq(ctx.regs.pc, 0x0101);
} END_TEST

START_TEST(test_step_dec_b) {
    u8 code[] = {0x05};
    setup_test_cart(code, sizeof(code));
    ctx.regs.b = 0x42;

    bool ok = cpu_step();
    ck_assert_int_eq(ok, true);
    ck_assert_uint_eq(ctx.cur_opcode, 0x05);
    ck_assert_ptr_nonnull(ctx.cur_inst);
    ck_assert_int_eq(ctx.cur_inst->type, IN_DEC);
    ck_assert_int_eq(ctx.cur_inst->mode, AM_R);
    ck_assert_int_eq(ctx.cur_inst->reg_1, RT_B);
    ck_assert_uint_eq(ctx.fetched_data, 0x42);
    ck_assert_uint_eq(ctx.regs.pc, 0x0101);
} END_TEST

START_TEST(test_step_ld_c_d8) {
    u8 code[] = {0x0E, 0x77};
    setup_test_cart(code, sizeof(code));

    bool ok = cpu_step();
    ck_assert_int_eq(ok, true);
    ck_assert_uint_eq(ctx.cur_opcode, 0x0E);
    ck_assert_ptr_nonnull(ctx.cur_inst);
    ck_assert_int_eq(ctx.cur_inst->type, IN_LD);
    ck_assert_int_eq(ctx.cur_inst->mode, AM_R_D8);
    ck_assert_int_eq(ctx.cur_inst->reg_1, RT_C);
    ck_assert_uint_eq(ctx.fetched_data, 0x77);
    ck_assert_uint_eq(ctx.regs.pc, 0x0102);
} END_TEST

START_TEST(test_step_xor_a) {
    u8 code[] = {0xAF};
    setup_test_cart(code, sizeof(code));
    ctx.regs.a = 0x99;

    bool ok = cpu_step();
    ck_assert_int_eq(ok, true);
    ck_assert_uint_eq(ctx.cur_opcode, 0xAF);
    ck_assert_ptr_nonnull(ctx.cur_inst);
    ck_assert_int_eq(ctx.cur_inst->type, IN_XOR);
    ck_assert_int_eq(ctx.cur_inst->mode, AM_R);
    ck_assert_int_eq(ctx.cur_inst->reg_1, RT_A);
    ck_assert_uint_eq(ctx.fetched_data, 0x99);
    ck_assert_uint_eq(ctx.regs.pc, 0x0101);
} END_TEST

START_TEST(test_step_jp_d16) {
    u8 code[] = {0xC3, 0x50, 0x01}; /* Little-endian: 0x0150 */
    setup_test_cart(code, sizeof(code));

    bool ok = cpu_step();
    ck_assert_int_eq(ok, true);
    ck_assert_uint_eq(ctx.cur_opcode, 0xC3);
    ck_assert_ptr_nonnull(ctx.cur_inst);
    ck_assert_int_eq(ctx.cur_inst->type, IN_JP);
    ck_assert_int_eq(ctx.cur_inst->mode, AM_D16);
    ck_assert_uint_eq(ctx.fetched_data, 0x0150);
    ck_assert_uint_eq(ctx.regs.pc, 0x0103);
} END_TEST

START_TEST(test_step_sequential_program) {
    /* Program składający się z wszystkich 5 instrukcji pod rząd:
     * 0x0100: NOP
     * 0x0101: DEC B
     * 0x0102: LD C, 0x5A
     * 0x0104: XOR A
     * 0x0105: JP 0x0200 (0x00, 0x02)
     */
    u8 program[] = {
        0x00,             /* NOP */
        0x05,             /* DEC B */
        0x0E, 0x5A,       /* LD C, $5A */
        0xAF,             /* XOR A */
        0xC3, 0x00, 0x02  /* JP $0200 */
    };
    setup_test_cart(program, sizeof(program));
    ctx.regs.b = 0x10;
    ctx.regs.a = 0xAA;

    /* Krok 1: NOP */
    ck_assert_int_eq(cpu_step(), true);
    ck_assert_uint_eq(ctx.cur_opcode, 0x00);
    ck_assert_int_eq(ctx.cur_inst->type, IN_NOP);
    ck_assert_uint_eq(ctx.regs.pc, 0x0101);

    /* Krok 2: DEC B */
    ck_assert_int_eq(cpu_step(), true);
    ck_assert_uint_eq(ctx.cur_opcode, 0x05);
    ck_assert_int_eq(ctx.cur_inst->type, IN_DEC);
    ck_assert_uint_eq(ctx.fetched_data, 0x10);
    ck_assert_uint_eq(ctx.regs.pc, 0x0102);

    /* Krok 3: LD C, 0x5A */
    ck_assert_int_eq(cpu_step(), true);
    ck_assert_uint_eq(ctx.cur_opcode, 0x0E);
    ck_assert_int_eq(ctx.cur_inst->type, IN_LD);
    ck_assert_uint_eq(ctx.fetched_data, 0x5A);
    ck_assert_uint_eq(ctx.regs.pc, 0x0104);

    /* Krok 4: XOR A */
    ck_assert_int_eq(cpu_step(), true);
    ck_assert_uint_eq(ctx.cur_opcode, 0xAF);
    ck_assert_int_eq(ctx.cur_inst->type, IN_XOR);
    ck_assert_uint_eq(ctx.fetched_data, 0xAA);
    ck_assert_uint_eq(ctx.regs.pc, 0x0105);

    /* Krok 5: JP 0x0200 */
    ck_assert_int_eq(cpu_step(), true);
    ck_assert_uint_eq(ctx.cur_opcode, 0xC3);
    ck_assert_int_eq(ctx.cur_inst->type, IN_JP);
    ck_assert_uint_eq(ctx.fetched_data, 0x0200);
    ck_assert_uint_eq(ctx.regs.pc, 0x0108);
} END_TEST

START_TEST(test_step_halted_cpu) {
    u8 code[] = {0x00};
    setup_test_cart(code, sizeof(code));
    ctx.halted = true;

    bool ok = cpu_step();
    ck_assert_int_eq(ok, true);
    /* Jeśli CPU jest w stanie HALT, nie powinien pobierać instrukcji ani zwiększać PC */
    ck_assert_uint_eq(ctx.regs.pc, 0x0100);
} END_TEST

/* ========================================================================= */
/* Konfiguracja i uruchomienie zestawów testów                                */
/* ========================================================================= */

Suite *cpu_instruction_suite(void) {
    Suite *s = suite_create("cpu_instructions");

    TCase *tc_lookup = tcase_create("opcode_lookup");
    tcase_add_test(tc_lookup, test_opcode_00_nop);
    tcase_add_test(tc_lookup, test_opcode_05_dec_b);
    tcase_add_test(tc_lookup, test_opcode_0e_ld_c_d8);
    tcase_add_test(tc_lookup, test_opcode_af_xor_a);
    tcase_add_test(tc_lookup, test_opcode_c3_jp_d16);
    tcase_add_test(tc_lookup, test_unimplemented_opcodes_return_null);
    suite_add_tcase(s, tc_lookup);

    TCase *tc_regs = tcase_create("cpu_registers");
    tcase_add_test(tc_regs, test_cpu_read_reg_8bit);
    tcase_add_test(tc_regs, test_cpu_read_reg_16bit);
    tcase_add_test(tc_regs, test_cpu_read_reg_sp_pc);
    suite_add_tcase(s, tc_regs);

    TCase *tc_exec = tcase_create("cpu_step_execution");
    tcase_add_test(tc_exec, test_step_nop);
    tcase_add_test(tc_exec, test_step_dec_b);
    tcase_add_test(tc_exec, test_step_ld_c_d8);
    tcase_add_test(tc_exec, test_step_xor_a);
    tcase_add_test(tc_exec, test_step_jp_d16);
    tcase_add_test(tc_exec, test_step_sequential_program);
    tcase_add_test(tc_exec, test_step_halted_cpu);
    suite_add_tcase(s, tc_exec);

    return s;
}

int main(void) {
    Suite *s = cpu_instruction_suite();
    SRunner *sr = srunner_create(s);

    srunner_run_all(sr, CK_NORMAL);
    int nf = srunner_ntests_failed(sr);
    srunner_free(sr);

    return nf == 0 ? 0 : -1;
}
