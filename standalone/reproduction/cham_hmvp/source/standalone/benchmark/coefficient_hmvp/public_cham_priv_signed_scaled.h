// N256 coefficient PRIV: original row/column permutation with sign correction before store.
// Prepared masks follow the indexed output column; pointer constraints account for loop updates.
static void public_cham_priv_scaled_signed(const uint64_t *src, uint64_t *dst, uint32_t n, const uint64_t *sign, uint64_t q) {
  uint64_t *carry_rw = carry;
  uint64_t *column_rw = column;
  asm volatile(
      "vsetivli zero, 8, e64, m1, ta, ma\n"
      "mv a7, %[n]\n"
      "li a6, 0\n"
      "vle64.v v8, (%[stride])\n"
      "1:\n"
      "ld t0, 0(%[carry])\n"
      "slli t0, t0, 6\n"
      "add t1, %[index], t0\n"
      "vle64.v v9, (t1)\n"          /* idx0 */
      "vadd.vx v12, v8, a6\n"
      "vloxei64.v v10, (%[src]), v12\n" /* src0 */
      "vrgather.vv v11, v10, v9\n"  /* data0 */
      "ld t0, 8(%[carry])\n"
      "slli t0, t0, 6\n"
      "add t1, %[index], t0\n"
      "vle64.v v13, (t1)\n"         /* idx1 */
      "addi t1, a6, 8\n"
      "vadd.vx v16, v8, t1\n"
      "vloxei64.v v14, (%[src]), v16\n" /* src1 */
      "vrgather.vv v15, v14, v13\n" /* data1 */
      "ld t0, 0(%[column])\n"
      "slli t0, t0, 3\n"
      "vadd.vx v12, v8, t0\n"
      "slli t2, a6, 3\n"
      "add t2, %[sign], t2\n"
      "vle64.v v17, (t2)\n"
      "vrsub.vx v18, v11, %[q]\n"
      "vsub.vx v19, v18, %[q]\n"
      "vminu.vv v18, v18, v19\n"
      "vxor.vv v18, v11, v18\n"
      "vand.vv v18, v18, v17\n"
      "vxor.vv v11, v11, v18\n"
      "vsoxei64.v v11, (%[dst]), v12\n"
      "ld t0, 8(%[column])\n"
      "slli t0, t0, 3\n"
      "vadd.vx v16, v8, t0\n"
      "addi t2, t2, 64\n"
      "vle64.v v17, (t2)\n"
      "vrsub.vx v18, v15, %[q]\n"
      "vsub.vx v19, v18, %[q]\n"
      "vminu.vv v18, v18, v19\n"
      "vxor.vv v18, v15, v18\n"
      "vand.vv v18, v18, v17\n"
      "vxor.vv v15, v15, v18\n"
      "vsoxei64.v v15, (%[dst]), v16\n"
      "addi a6, a6, 16\n"
      "addi %[carry], %[carry], 16\n"
      "addi %[column], %[column], 16\n"
      "bne a6, a7, 1b\n"
      "fence rw, rw\n"
      : [carry] "+r"(carry_rw), [column] "+r"(column_rw)
      : [src] "r"(src), [dst] "r"(dst), [stride] "r"(stride_offsets),
        [index] "r"(inverse_index), [n] "r"((uint64_t)n), [sign] "r"(sign), [q] "r"(q)
      : "memory", "a6", "a7", "t0", "t1", "t2",
        "v8", "v9", "v10", "v11", "v12", "v13", "v14", "v15", "v16", "v17", "v18", "v19");
}
