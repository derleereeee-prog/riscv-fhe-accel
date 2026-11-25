# Evidence coverage for the current manuscript

The project writing entry is `paper/draft6_single.tex` in the working workspace. Final English pagination and submission binding remain open. The archived October `draft_v7` is an earlier review snapshot.

| Current manuscript material | Evidence and replay status |
|---|---|
| Evaluation setup and 64×64 full online comparison | [Main comparison](MAIN_COMPARISON.md), [identities](evidence/main_comparison.json), and [frozen build recipe](recipe.json). Historical raw console, stats and configs are identified by hash in the original evidence export. QEMU includes the full output and repeated prepared execution checks. |
| 64×64 phase breakdown, preparation and storage | [Final guest result fields](evidence/allopt/result.json); use the named phase fields rather than adding nested KeySwitch to packing. The storage claim concerns the recorded key-table copies. |
| Parameter coverage and five matrix shapes | The project-local records are indexed by `worklog/paper_review_rectification_20261027/wp5_late_shape_evidence.json` and `worklog/PAPER_V7_CHAPTER4_V6_ITERATION_20261024.json`. Per-point evidence export for the present manuscript is pending. |
| Operator analysis and Ara observations | The current manuscript's operator table and selected Ara comparisons still need per-row bindings and validated assets on this branch. The root Ara gitlink remains the public baseline. The archived Ara-derived files needed by the frozen main guest are included in the recipe's source closure. |
| MNIST | [Three-layer reproduction](MNIST_README.md). 10×64 timing and three functional gates are recorded. 64×784 and 64×64 timing remain pending. |

Only the sources needed by the frozen main guest are copied from Ara. Its original commit is identified in the build recipe. A GitHub clone of the public baseline cannot resolve the project-specific Ara commit from that identifier alone.
