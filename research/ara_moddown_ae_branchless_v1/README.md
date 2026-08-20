# ModDown A–E branchless V1 artifacts

Read [RESULTS.md](RESULTS.md) first.  It is the authoritative B0/A1 conclusion.

* `baseline/`: copied frozen B0 ELF, disassembly, and three successful logs.
* `a1/`: A1 build log, ELF, disassembly, checksums, and three successful logs.
* `source/`: B0/A1 kernel snapshots plus the unchanged formal driver.
* `edge_test/`: host formula edge/random test used in the correctness gate.

The independent A1 app was built under the detached Ara baseline worktree as
`apps/fhe_moddown_ae_a1`; the only compiled arithmetic edit is in its
`moddown_step.c` A–E block.  No RTL or frozen B0 artifact was modified.
