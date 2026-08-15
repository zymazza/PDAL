# Expanded reference-suite opportunity ledger

This ledger applies D0239's speed-first rule to the exact r1-r14 baseline and
B0241--B0256's measured follow-ups.  It ranks complete workflows, not stage
count.  A row may advance
only after its pinned-PDAL baseline, complete-process profile, exactness gate,
and refusal boundary are reproducible.  Supporting r10/r14 variants have zero
headline weight.

Reference machine: Ryzen 9 7900, RTX 4090/SM89, driver 610.43.03, CUDA 13.3,
Release `-O3 -DNDEBUG`, NVMe/ext4, frozen UTC epoch 1704067200.  Each headline
row has one warmup and three alternating measured pairs.  Cold rows use
file-scoped `POSIX_FADV_DONTNEED` before every process and no warmup.

| Priority | Workload | Warm PDAL / PDG | Cold PDAL / PDG | Current direction |
| ---: | --- | ---: | ---: | --- |
| closed | `r14-convert-compress` | corrected final 0.424352 / 0.279947 s (**1.515827x**) | corrected final 0.434776 / 0.288992 s (**1.504457x**) | B0251 selects exact two-worker fixed-50K chunk compression only for the literal 1M format-7 reference layout; B0252 requalifies the fail-closed final launcher. The production primitive is 1.735238x; 13 cases/21 executions prove bytes, activation, refusals, and determinism. Six variants remain serial host-selected. |
| closed | `r10-decimate` | final public 0.382460 / 0.381463 s (1.002615x) | final public 0.385262 / 0.387949 s (0.993073x) | B0249 retains the literal direct-host route because it resolves 1.041226x/1.034230x warm/cold against the same-final engine path. B0254's four-worker prototype resolves warm but is unresolved cold at paired 1.002292x +/- 0.009367, so r10 retains the default reader; format-7 decode, not voxel selection, dominates. |
| closed | `r7-dsm` | final 21-pair 0.212821 / 0.206251 s (**1.031858x**) | final 21-pair 0.214952 / 0.210655 s (**1.020398x**) | B0254 retains four ordered reader workers only for the literal 1M compressed format-7/36-byte r7 route. Complete TIFF metadata/bytes, streams, status, and refusals are exact; every neighboring shape keeps its prior path. |
| closed | `r9-polygon-clip` | corrected 0.344605 / 0.366538 s (0.940162x) | corrected 0.348580 / 0.365295 s (0.954243x) | B0247 fixes the axis-swapped empty workload. The substantive 473,825-point graph stays engine/host selected because integrated direct-exec and private embedded-CLI prototypes both resolve slower than pinned PDAL. |
| closed | `r12-tile` | retained 0.463856 / 0.479606 s (0.967160x) | retained 0.468982 / 0.481842 s (0.973312x) | B0246 rejects direct delegation and 1/2/4/6/8 reader-worker tuning. The same-final route A/B is unresolved warm and cold; the literal graph remains engine/host selected. |
| closed | `r13-merge` | corrected prototype 0.486383 / 0.481601 s (1.009929x, 21 pairs) | corrected prototype 0.491861 / 0.491278 s (1.001186x, 41 pairs) | B0245 rejects the one-worker route: warm resolves but cold does not. The matcher/override are removed and the B0240/B0243 engine/host path remains selected. |
| closed | `r8-colorize` | 1.627408 / 1.630591 s (0.998048x) | 1.636606 / 1.638129 s (0.999070x) | B0243 rejects B0242's exact direct-delegation prototype: the corrected-final 21-pair route A/B remains unresolved and the direct prototype resolves slower cold versus pinned PDAL. Keep the engine/host path; reprojection, GDAL colorization, and LAZ I/O remain host-owned. |
| active | `r11-classify-refine` | final 9-pair 6.986366 / 1.621280 s (**4.309167x**) | final 9-pair 7.013202 / 1.613731 s (**4.345954x**) | B0258/D0257 run the exact statistical-outlier and neighbor-classifier per-point kNN passes on fixed-chunk host workers over the shared read-only nanoflann index; bit-identical rows, serial reduction/vote application unchanged. The serial control is 1.035408x. Forcing the CUDA statistical outlier alone is exact but slower (4.069126x); a shared-device SMRF -> outlier -> classifier composition is the recorded next candidate. |

All eight added headlines now have a complete measured slice. B0254 completes
the LAZ reader screen, rejects the forced-inline hot-loop prototype, selects
four workers only for the bounded r7 headline, and rejects r10 promotion after
its cold interval spans parity. B0251/B0252 close the writer hypothesis with a
bounded exact selector; B0250's earlier r14 reader-worker sweep also remains
rejected. B0249 closes r10
after exact direct-host dispatch removes unused engine startup in both cache
states; its profile shows voxel selection itself is not the opportunity.
B0248 closes r7 after the same bounded startup removal. B0247 closes corrected r9
after direct-exec and private embedded-CLI prototypes resolve slower. B0246
closes r12 after both direct delegation and reader-worker tuning fail
their gates. B0245 closes r13's warm-positive but cold-unresolved one-reader-
worker prototype. B0243 rejected r8's exact but unproved direct-host prototype,
and B0241 closed r11's regression without selecting a new native backend. B0256
supersedes B0255's unsafe cache adoption, removes r11's redundant second KD3
build only after an explicit fresh-tree invalidation, and resolves
1.029892x/1.037311x warm/cold without changing its host route; the explicit
large-LOF cache lane
remains exact and measured 20.295840x pinned PDAL on its 4M proof. B0257
rejected the neighbor-vote seam by attribution (about 0.1% of wall) and B0258
took the measured limiter instead: the two serial per-point kNN passes now run
on exact fixed-chunk host workers, moving r11 to 4.309167x/4.345954x
warm/cold. The largest remaining absolute candidate walls are r6 (about
2.0 s), r8 (1.66 s), r11 (1.62 s), r4 (1.26 s), and r2 (1.21 s).

Current aggregate results (B0258):

- warm equal-workload geometric mean: **1.401126x**;
- warm total-wall speedup: **2.407033x** (27.486241 / 11.419137 s);
- cold equal-workload geometric mean: **1.410744x**;
- cold total-wall speedup: **2.408896x** (27.543576 / 11.434108 s).

The large current wins are r2, r4, r6, r11, and bounded r14. No aggregate may
omit or downweight a loss; a missing, failed, malformed, or inexact report
makes the suite incomplete. The three-pair aggregate's r11 rows are 4.297126x
warm and 4.279659x cold; B0258's independent nine-pair final-binary warm/cold
qualifications are the r11 selection evidence.

The fresh aggregate uses one final launcher hash and one pinned-oracle hash for
all fourteen rows; B0251 separately records the selected shared-library hash,
and aggregation fails closed on executable or r9-cardinality drift. Warm/cold
aggregate reports hash to
`a6df24912563e2720b61511f74f85b74afe2ff210a054a9e23a27c34f90bbd68`
and `62fb48d21f24da656d52d982bc88d1bf6c32b7bfbc265c0fb7d6d4e91bab1da7`.
It also uses the harness-owned clock namespace so thin routes are
actually exercised. B0247's corrected substantive r9 row supersedes B0243's empty-r9
aggregate. B0247's r9,
B0246's r12, B0245's r13, and B0243's r8 prototype reports are stronger
rejection checks; they are not mixed with suite rounds. B0244's aggregate
describes its removed pre-correction prototype and is historical only.

Complete-process profile payload SHA-256 values (hash of the sorted per-file
hash manifest) are:

- r7 `73d9fdf221a19e819f8e9ce1012250a26d71020d395ffbae676b117423f1b3ce`;
- r7 after B0248 direct dispatch: human-readable child profile report
  `550fc97aed7c4c69a9aaef2643ebf26a79475431e1caf6487193e348263a942f`;
- r7 after B0254 bounded four-worker selection: final public profile payload
  `fd575c7a6cdb452edbacd5d23a3ca5aad5f63b77863cad3e9df5821dca970b12`;
  its descendant timer-reset warning permits limiter attribution only;
- r8 before B0242
  `dd5ed76ad621e29d97d80b1bd87b479e3456dcaa97497b5ca479427a71d671dd`;
- r8 rejected direct prototype after B0242
  `e6bb518b6aa5bd25fdee88abe6b501ff899eb78d4efa669254dc1e1a81023cb9`;
- r8 retained engine path after B0243
  `43b09de62e373631688b99c59b313cc81688a5ab9192686efd138041bad02e42`;
- r9 pre-correction empty workload (historical)
  `1151b194a02b08ce32695ba56ec5d8018ddd2ba5b80f1112f836b116e0050ac1`;
- r9 corrected retained candidate
  `58ac1db7d52db0191c3fabc1241040dea35d4d69b09a8f8b536d4ec4a8220bc3`;
- r9 corrected pinned oracle
  `fd980bde1a47a6143919987c4353ac1b696a5d950385aea29a9bd76cd446374a`;
- r10 `1c3e5f2fd5d9e6f140cfbafeb44bc2f66de9163e13d498240192dedae9f07a01`;
- r10 after B0249 direct dispatch: human-readable child profile report
  `c5645b7ab5b5e1b1fc1621804dc1b29e1a74fef30b742cdce6c8fd7929515ffe`;
- r11 before B0241
  `88622496099877cc03a501e6be3dcea963f88302ef2db38e4e6bc3224cf2b942`;
- r11 after B0241
  `36b5c918cd4e90538ddeef92dbe783bf7781df435c81c9492a3ff7e068ffe26b`;
- r11 after B0255 unsafe first host-index reuse (historical)
  `92ae565ad4a06f3f15e4ce7fe2c2f33a7ecae990dcae09297b005bb461dd789e`;
- r11 after B0256 corrected fresh host-index reuse
  `3ea0b3b34d09b124d03da70cb85b8520e8b5893d2666dad85c846f4e42e94254`;
- r11 B0257 in-process neighborhood attribution report (harness, not a
  sampled profile; `gprofng` totals on this machine are undersampled 7--10x)
  `d07a8910e2167b5d9158c44998f555b915507d1657b5bf73a46eb5ec3d1a70b4`;
- r11 B0258 final warm/cold host-worker reports
  `a248c80f31c497fcc68dc7b16bc2512655c08df3bd71896720087aa48730788d` and
  `c209461448a19c0f2bd92033db3657b94e2041fd0049eea644be7e792b7bd42c`;
- r12 `c9d2702460bc20d7d7c601285f225d2dcca95ea8d0a304703bd7602841aabaaa`;
- r13 before B0244
  `151576d0de3745a2cb88566305b14bd7fbb8af705e15a3026be472c402fc8730`;
- r13 rejected prototype after B0244
  `870441a80afc549619a16b23bd44f747d9e9d20a54347081de652429c7f6a65d`;
- r14 `aa72843127b28b3942268a22e7af2a1a484cdd7667817701cb5eb30ee83ce908`.
- r14 after B0250 all-direction matrix and reader-worker rejection: public
  profile payload
  `76403e4a678bf4d7f7c96e74230e69f691b05ceb848172ee38f669a76fa3413b`;
  its descendant timer-reset warning forbids a function-level CPU share.
- r14 after B0251 selected two-worker compression: final public profile
  payload `d0ef22606d24d46f8427978edc3d09f96e9abb73378161303579174c2193adad`;
  the same descendant timer warning is retained and disclosed.
- r14 after B0252's fail-closed launcher correction: corrected-final public
  profile payload
  `042a4f0546e4e436e609963f6df5911b7671c24513f957e01c19688330f8d23c`;
  the same descendant timer warning is retained and disclosed.
