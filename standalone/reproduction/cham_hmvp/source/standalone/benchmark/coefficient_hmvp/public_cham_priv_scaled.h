// Derived from the canonical PRIV kernel: same registers and instruction order.
// Only the loop end is an operand (N bytes = (N/8) columns * 8 bytes).
// Included after auto_compare.c so its original tables remain shared.
static void public_cham_priv_scaled(const uint64_t *src, uint64_t *dst, uint32_t n) {
  uint64_t *carry_rw = carry;
  uint64_t *column_rw = column;
  asm volatile(
      "vsetivli zero, 8, e64, m1, ta, ma\n"
      "mv a7, %6\n"
      "li a6, 0\n"
      "vle64.v v8, (%4)\n"
      "1:\n"
      "ld t0, 0(%2)\n"
      "slli t0, t0, 6\n"
      "add t1, %5, t0\n"
      "vle64.v v9, (t1)\n"          /* idx0 */
      "vadd.vx v12, v8, a6\n"
      "vloxei64.v v10, (%0), v12\n" /* src0 */
      "vrgather.vv v11, v10, v9\n"  /* data0 */
      "ld t0, 8(%2)\n"
      "slli t0, t0, 6\n"
      "add t1, %5, t0\n"
      "vle64.v v13, (t1)\n"         /* idx1 */
      "addi t1, a6, 8\n"
      "vadd.vx v16, v8, t1\n"
      "vloxei64.v v14, (%0), v16\n" /* src1 */
      "vrgather.vv v15, v14, v13\n" /* data1 */
      "ld t0, 0(%3)\n"
      "slli t0, t0, 3\n"
      "vadd.vx v12, v8, t0\n"
      "vsoxei64.v v11, (%1), v12\n"
      "ld t0, 8(%3)\n"
      "slli t0, t0, 3\n"
      "vadd.vx v16, v8, t0\n"
      "vsoxei64.v v15, (%1), v16\n"
      "addi a6, a6, 16\n"
      "addi %2, %2, 16\n"
      "addi %3, %3, 16\n"
      "bne a6, a7, 1b\n"
      "fence rw, rw\n"
      :
      : "r"(src), "r"(dst), "r"(carry_rw), "r"(column_rw),
        "r"(stride_offsets), "r"(inverse_index), "r"((uint64_t)n)
      : "memory", "a6", "a7", "t0", "t1",
        "v8", "v9", "v10", "v11", "v12", "v13", "v14", "v15", "v16");
}
