# Guest-cost census - the non-walk half of the JSRF frame at 99th Street

Desk synthesis, 2026-11-17. Commissioned by the project owner via the flight coordinator (JSRF
round-2 chat): everything known about where the NON-walk portion of
the guest main thread's frame time goes at 99th Street, and what in
it is attackable. DESK ONLY: no console contact, no builds, no
GitHub writes. New data work in this census: a fresh parse of all
three PGO harvests' `.gcda` bytes on the LOQ (parser validated
against all three on-record censuses exactly - §2.1), producing the
first per-function census of the main harvest, the training data
behind the currently shipped lineage.

Grades used throughout: **MEASURED** (a number from a named record,
within its own build/window), **CENSUS** (arc-execution counts from
`.gcda` bytes - an execution-volume proxy, never cycles or time),
**INFERENCE** (labelled reasoning from measured facts), **THEORY**
(unmeasured mechanism), **HANDOFF** (another agent's data, not
coordinator-verified).

## 0. Bottom line

1. **The guest main thread has never been timed directly.** No
   instrument in any record splits its frame into game logic vs
   D3D produce vs kernel waits. What exists is (a) the executor's
   mirror image - the walk gets faster and ~78% of the saving
   reappears as executor *sleep*, proving the guest side paces
   the frame - and (b) the PGO arc census, which counts
   executions inside the recompiled guest code but measures no
   time. This census assembles both and marks the seam between
   them honestly: the budget in §1 has a named hole exactly
   where "guest logic, ms/frame" should be.
2. **The census can name the hot guest functions, and the list
   is stable.** The current lineage's own training data (main
   harvest, parsed here for the first time) and the round-1
   harvest agree on 21 of their top 25 functions. One function,
   `sub_00191440` - placed by two records on the title's D3D
   make-space/produce path - is 26.4% of all guest execution
   volume in the main census and the #1 guest function in both.
   The guest side's execution is intrinsic loops with dense
   memory traffic, not call overhead (CENSUS-DOSSIER's verdict,
   reconfirmed on the main data).
3. **The helper/guest split is training-mix-sensitive; the
   ranking is not.** Round-1's census put runtime helpers at
   49.3% of arc volume; the main census puts them at 19.1%.
   Almost the entire swing is one function, `recomp_p32`,
   whose recorded execution rate differs ~10x between the two
   training runs while its code shape is byte-identical
   (same cfg checksum) and every other top function scaled
   ~2x with the second boot. Cause is not decidable from the
   records (§2.4). Any future census quoted without its
   training recipe is meaningless at the split level.
4. **In the shipped binary, the census's helper mass mostly
   executes inside guest functions anyway.** The F1 disassembly
   study (CENSUS-DOSSIER §8) proved the shipped USE build
   inlines ~93% of accessor call sites; the GEN build that
   produced the census outlined them. So the shipped guest
   thread's cost ≈ guest function bodies *with* their inlined
   accessor work - the census's guest-function shares
   understate shipped guest-function cost, and its helper
   shares overstate shipped helper cost, by the same folded
   amount.
5. **The largest measured guest-side effect is a codegen-shape
   effect, and it is already banked.** dc56a63's source-level
   force-inline of the accessor family cost ~4% of patrol
   speed; its revert priced +4.09% pooled (SEPARATOR-PRICE)
   and is in the shipped lineage (main-cycle ADOPT MAIN,
   +0.93% pooled vs v0.5.0). What remains in guest logic is
   smaller, less certain, and itemised in §3 with the evidence
   against each item stated as plainly as the evidence for it.

## 1. The frame-time budget at 99th, as currently known

### 1.1 The two denominators (read first)

No record defines a single frame clock. The patrol's progress
metric, steps/s, implies a step period (~26.5 ms at the current
lineage's pooled 37.805 steps/s, MAIN-CYCLE) **if** steps are
frames; the executor's own per-frame accounting (walk + asleep)
sums to 30.6-31.4 ms on the A/B build. GAME-THREAD-STUDY §3.3
identifies the gap (~4-5 ms/f) as an accounting artefact - the
[perf] denominator is the renderer's frame counter, SPEED steps
are guest simulation steps, and the two are not proven identical.
The budget below therefore keeps each figure in its own
denominator and never sums across them.

### 1.2 Budget table

| Component | Figure | Denominator / build | Source | Grade |
|---|---|---|---|
| Patrol rate, current shipped lineage (main @ 65ecb84 + its fresh profile; the v0.5.5 base) | **37.805 steps/s** pooled (CONTROL v0.5.0: 37.457; delta +0.93%, CI [+0.32, +1.55]) | steps (guest sim steps) | MAIN-CYCLE | MEASURED |
| Executor walk | 14.234 ms/f (arm A, switches off) → 10.710 (arm C, all on) | executor frames, A/B build (-O3 unprofiled, js84it @ e8df027) | AB-99TH | MEASURED |
| Executor asleep (waiting on guest produce / queue) | 17.129 ms/f (A) → 19.876 (C) | same window | SEPARATOR Task 1, via GAME-THREAD-STUDY §4 | MEASURED |
| Executor cycle (walk + asleep) | 31.363 (A) → 30.586 (C) | same window | GAME-THREAD-STUDY §4 | MEASURED |
| Walk saving converted to sleep | A→B 86%, A→C **78%** | same window | GAME-THREAD-STUDY §4 | MEASURED |
| Executor walk, shipped v0.5.0 patrol | 17.74-18.53 ms/f, 22.8-23.1 µs/draw, 779-803 draws/f | shipped build windows | VPBATCH-TIER1 | MEASURED |
| Produce-busy (CPU sum across produce threads - **not** a wall clock) | 27.06-27.57 ms/pass, shipped patrol | per pass | VPBATCH-TIER1 | MEASURED |
| Renderer CPU / idle | 8.150 ms/f / idle 71.7% of window (arm A) | A/B window | AB-99TH | MEASURED |
| GPU | 5.818 ms/f (arm A); 5.65-5.69 (arms B/C) | A/B window | AB-99TH | MEASURED |
| Pushbuffer volume | ~236,900 words/f; ~123 executor sleeps/f | A/B window | AB-99TH [perf] lines | MEASURED |
| Walk internals: index ingest + narrowing | ingest16 1,069 µs/f + narrow 204 µs/f = **1.274 ms/f** (~9% of the A/B walk; the other ~91% was unsplit until segtime2) | v0.5.0-lineage segtime run | LEG4 / P1-SEGTIME | MEASURED |
| **Guest main thread: game logic** | **no figure exists** | - | GAME-THREAD-STUDY §3.3, §7 | - |
| **Guest main thread: D3D produce** | **no figure exists** (visible only as executor asleep + produce-busy) | - | GAME-THREAD-STUDY §3.3 | - |
| **Guest main thread: kernel/fence/FLIPQ waits** | **no figure exists** (the waits are known to exist; never totalled per frame) | - | GAME-THREAD-STUDY §3.3, §6 L4 | - |
| Guest execution mix (volume, not time) | guest functions 80.9% / runtime helpers 19.1% of arc volume (main census); 50.7% / 49.3% (round-1 census) | GEN-build training windows | §2 of this census | CENSUS |

### 1.3 What the budget does and does not say

- The frame is guest-paced: that is the walk/sleep
  conservation's direct meaning (GAME-THREAD-STUDY §0.1, §4).
  When the host walk got 3.52 ms/f faster (A→C), the patrol
  gained only the non-converted fraction; the executor simply
  waited longer for the guest to produce the next words.
- The guest thread's total per-frame work (logic + produce +
  its own waits) is bounded above by the frame period and
  below by the produce rate the executor's sleep implies, but
  no record splits it. **Any document that quotes a ms/frame
  figure for "guest logic" is inventing it.** The census in
  §2 is the finest-grained guest-side evidence that exists,
  and it counts executions, not time.
- Off-loop scale (LEG1, via GAME-THREAD-STUDY §3.1):
  Rokkaku-dai produce-busy 15.36 ms/pass at 60.21 steps/s;
  Hikage 16.52-16.61 at the 60 cap. The patrol's produce load
  is ~1.7x the off-loop areas'. Whether the guest-bound
  conclusion holds per-area is INFERENCE from produce load,
  not a guest-thread measurement (GAME-THREAD-STUDY §7.5).

## 2. The census: hottest guest-side functions and families

### 2.1 Method and validation (new parse, this census)

The three harvests are the GEN builds' `.gcda` dumps: round-1
(`~/pgo-harvest-combine-2026-11-11`, one boot, the shipped
v0.5.0 profile's training data), fresh
(`~/pgo-harvest-stack-2026-11-14`, two boots, the dc56a63-era
gen), and main (`~/pgo-harvest-main-2026-11-15`, two boots,
the current shipped lineage's training data; manifest sha256
b2d9fe3c…). A purpose-written parser (format per STUDY-HARVEST:
16-byte header; tag + signed-byte-length records; negative
length = elided all-zero counters; every file ends with a
4-byte zero footer the record walk does not consume) reproduced
all three on-record censuses **exactly**:

| Harvest | FUNCTION | Executed | Total arc mass |
|---|---|---|---|
| round-1 | 9,468 ✓ | 2,945 ✓ | 34,819,296,848 ✓ (matches STUDY-HARVEST) |
| fresh | 9,584 ✓ | 3,180 ✓ | 63,697,060,025 ✓ (matches STUDY-HARVEST) |
| main | 9,468 ✓ | 2,995 ✓ (per-file table matches MAIN-CYCLE line for line) | **42,845,771,577 (first publication)** |

Names: `.gcda` files carry idents, not names, and no `.gcno`
survives anywhere (CENSUS-DOSSIER §1.1). Round-1's functions
were named in 2026-11-11 by GCC's `profile_id` CRC rule
(CENSUS-DOSSIER §1.3, 100% of executed weight named). Because
an ident is a pure function of (name, defining file, object
base), and the main gen's ident set is **identical** to
round-1's (9,468 of 9,468 idents common, per-TU), round-1's
resolved names transfer to the main harvest by (TU, ident).
The transfer was validated against the fresh harvest's
documented ident facts before use (sub_00191440's ident
present at 30.04B; recomp_p32's and recomp_w32's idents
absent, exactly as PROFILE-STUDY records). Result on main:
9,442/9,468 functions named, **100.00% of executed arc mass
named, zero unnamed executed functions**. The 26 unnamed
records are the same zero-weight residue as round-1's.

Weight proxy (CENSUS-DOSSIER §1.2, unchanged): a function's
weight is the sum of its arc counters - a block-execution
proxy. A small helper called billions of times and a large
function with a hot loop both score by volume; neither is a
cycle count. Shares below are shares of execution volume in
the GEN build's spelling, over a training window that mixes
front-end, transit, patrol and (for main) idle phases - not
patrol-only, and not the shipped binary's layout (§0.4).

### 2.2 The main census (current lineage's own training data)

Total arc mass 42,845,771,577 over two training boots
(front-end, Stg00 transit, 3 patrol cycles, 80 s idle each;
both uniform stock, MAIN-CYCLE). Concentration: top 10 =
59.4% of all mass, top 25 = 73.4% (round-1: 74.3% / 83.5% -
main is less concentrated only because round-1's #1 was the
p32 outlier, §2.4).

Per-TU: recomp_0008 carries 31,818,190,213 = **74.3%** of all
mass (round-1: 84.7%); recomp_0000 and recomp_0001 ~7.4%
each; recomp_0005 4.0%; recomp_0009 3.1%; recomp_0002 2.4%;
recomp_0006 1.2%; recomp_0003 and the stubs TU are zero in
every harvest. recomp_0008 (guest addresses
0x00189AF6-0x001A6160) is the 3D-heavy block in all three
censuses.

**Top 25, main census** (round-1 share alongside; roles from
CENSUS-DOSSIER §3 body reads, labelled inference there):

| # | Function | TU | Main arcs | Main share | R1 share | Note |
|---|---|---|---|---|---|---|
| 1 | sub_00191440 | 0008 | 11,328,167,891 | **26.44%** | 17.99% | 83-insn tight memory loop; the D3D make-space/produce path (see below) |
| 2 | XMM_MEM | 0008 | 2,712,650,548 | 6.33% | 3.56% | SSE load helper (outlined copy in GEN) |
| 3 | sub_00196520 | 0008 | 2,323,855,721 | 5.42% | 3.26% | 127-insn loop over memory |
| 4 | recomp_w32 | 0008 | 1,590,652,837 | 3.71% | 6.61% | store accessor (outlined in GEN) |
| 5 | sub_001962B0 | 0008 | 1,541,311,355 | 3.60% | 1.36% | SSE data mover; the one top function whose cfg changed (c716a13, §2.3) |
| 6 | sub_00195420 | 0008 | 1,398,337,490 | 3.26% | 2.00% | FP-heavy loop |
| 7 | sub_00197F90 | 0008 | 1,331,172,469 | 3.11% | 1.90% | branchy loop nest fanning to the shared leaf sub_00197EF0 |
| 8 | recomp_p32 | 0008 | 1,173,368,508 | 2.74% | **34.85%** | float/signed load accessor; the §2.4 anomaly |
| 9 | sub_001905F0 | 0008 | 1,170,573,190 | 2.73% | 1.62% | small shared utility, fan-in 29 (highest in R1 top set) |
| 10 | sub_001993A0 | 0008 | 872,154,964 | 2.04% | 1.19% | 194-insn loop |
| 11 | sub_00190A30 | 0008 | 720,277,138 | 1.68% | 1.02% | x87-heaviest top function (91 recomp_x87_in sites, R1 read) |
| 12 | sub_00017CC0 | 0000 | 702,252,667 | 1.64% | 1.02% | self-contained loop, 0 ABI calls, fan-in 17 |
| 13 | sub_0018DF10 | 0008 | 498,003,459 | 1.16% | 0.69% | 114-insn loop |
| 14 | XMM_MEM | 0001 | 412,790,907 | 0.96% | 0.56% | per-TU copy |
| 15 | sub_001957F0 | 0008 | 401,448,232 | 0.94% | 0.57% | FP-heavy, branchy |
| 16 | sub_00197EF0 | 0008 | 397,098,108 | 0.93% | 0.56% | tiny shared leaf, fan-in 28 from one caller |
| 17 | sub_00012A20 | 0000 | 362,708,609 | 0.85% | 0.46% | tiny leaf, 0 ABI calls |
| 18 | XMM_MEM | 0009 | 351,762,678 | 0.82% | 0.45% | per-TU copy |
| 19 | sub_000110A0 | 0000 | 343,074,953 | 0.80% | 0.48% | SSE mover, early range |
| 20 | XMM_STORE | 0008 | 337,875,264 | 0.79% | 0.47% | SSE store helper |
| 21 | sub_001916C0 | 0008 | 323,156,978 | 0.75% | 0.51% | tiny leaf, 0 ABI calls |
| 22 | sub_0018F3B0 | 0008 | 315,325,980 | 0.74% | 0.44% | FP loop |
| 23 | sub_000163D0 | 0000 | 313,397,190 | 0.73% | 0.42% | largest top-25 guest function (449 insns), mixed SSE+x87 |
| 24 | sub_0005E9B0 | 0001 | 261,589,270 | 0.61% | 0.33% | new to the top 25 in main |
| 25 | sub_00193D90 | 0008 | 247,561,046 | 0.58% | 0.41% | new to the top 25 in main |

**Helper families, aggregate across TUs (main census):**
XMM_MEM 3,743,805,853 (8.74%) - now the #1 helper family;
recomp_w32 1,590,665,204 (3.71%); recomp_p32 1,173,430,341
(2.74%); XMM_STORE 981,961,983 (2.29%); recomp_cvt_si32
265,468,806 (0.62%); recomp_frndint 169,104,684 (0.39%);
recomp_fist 80,739,044 (0.19%); recomp_p64 65,782,145
(0.15%); recomp_p8 51,538,562 (0.12%); recomp_lookup
35,762,530 (0.08%). All helpers together: 8,201,833,844 =
19.14%. Guest functions: 34,643,937,731 = 80.86%.

**The #1 function deserves its own paragraph.** Two records
independently place sub_00191440 on the title's D3D produce
path: GAME-THREAD-STUDY §3.3 names it as the make-space path
the guest's packet building runs inside, and the issue-#2
freeze mechanism lived in that same make-space wait
(ISSUE2-FREEZE). CENSUS-DOSSIER's body read: 83 guest
instructions, 34 memory ops, a tight inner loop at ~102K
iterations per entry (round-1 entry/maxarc shape; main:
94 arcs, hottest single arc 6.67B of its 11.33B total). In
plain terms: the single largest block of guest execution
volume in the game, on the current lineage's own training
data, is the loop that builds the pushbuffer the executor
then walks. The walk and the produce are the same pipeline
seen from its two ends - which is why this census and the
walk censuses keep convicting the same neighbourhood.

### 2.3 Cross-census stability (what three harvests agree on)

- Ident sets: round-1 and main are **identical** (9,468/9,468
  common idents); executed set moved by +51 gained / −1 lost.
  The fresh gen is the odd one (+116 functions, dc56a63's
  helper replication and drops, STUDY-HARVEST).
- cfg checksums: every top mover between round-1 and main has
  an identical cfg checksum **except** sub_001962B0 - exactly
  the function c716a13 re-inlined (it absorbed its callee
  sub_00190FB0, whose main-census weight is 0: fully inlined
  into its callers in the main gen, from 0.83% in round-1).
  The one predicted shape change is the one observed -
  a positive control on the whole comparison.
- Top-25 name overlap round-1 vs main: **21 of 25**. The two
  arrivals (sub_0005E9B0, sub_00193D90) were #24/#25-class in
  round-1 too; the two departures are recomp_p8 (fell to
  0.12% aggregate) and sub_00190FB0 (inlined away, above).
- Scaling: with two boots against round-1's one, nearly every
  top guest function scaled x1.8-2.2 in absolute arcs with
  unchanged shape. The exceptions are the accessor family
  (§2.4) and sub_001962B0 (x3.26, the c716a13 absorption).
- The fresh census is a restructuring exhibit, not a third
  opinion on the mix: with the accessors force-inlined at
  source level, sub_00191440's recorded mass ballooned to
  30.04B (77.6% of its TU) because its inlined accessor arcs
  were attributed to it. Same workload family, different
  attribution - the clearest demonstration in the records
  that arc attribution follows codegen spelling.

### 2.4 The p32 anomaly (open census-integrity flag)

recomp_p32's recorded mass fell from 12,132,879,940 (34.85%
of round-1) to 1,173,368,508 (2.74% of main) - a x0.10
absolute ratio across a change that doubled the training
boots - while recomp_w32 fell x0.69 and everything else at
the top scaled ~x2. Its cfg checksum is unchanged; its arc
shape is unchanged (3 arcs, one fast-path arc carrying
~all of it in both). The GEN builds' shapes are therefore
the same where it matters, and the difference is in what
the training runs actually executed: at the recorded window
sizes (round-1: 315 SPEED lines, one boot; main: 795 SPEED
lines over two boots) the implied p32 rates differ by more
than an order of magnitude, while sub_00191440's implied
rate agrees within ~30%.

The records do not decide the cause. The recipes differ in
phase mix (round-1: front-end + garage-anchor segment + 3
patrol cycles, PGO-CYCLE; main: front-end + Stg00 transit +
3 cycles + 80 s idle x2, MAIN-CYCLE), and no record carries
phase-resolved counters, so the p32-heavy state - wherever
it lives - cannot be localised. Consequences, stated
plainly:

- CENSUS-DOSSIER §1.4's inference that "accessor weight on
  the patrol is probably higher than the harvest average" is
  **not supported** by the main data: the more
  patrol-dominated harvest shows the *lower* accessor share.
  Treat that inference as retired.
- The helper/guest split from any single harvest is a
  property of the recipe as much as of the game. The
  ranking of guest functions is recipe-stable; the split is
  not.
- Nothing in §3 relies on the split. Where an attack surface
  cites accessor weight, it cites the shipped-binary
  evidence (F1) instead.

## 3. Candidate attack surfaces in guest logic

Each surface: the evidence for, the evidence against, and its
status. Estimates are planning figures from their source
records, labelled as such; none is a measurement of the
current shipped build unless it says so.

### 3.1 Accessor codegen shape (the dc56a63 class) - BANKED; residue small

- **For:** the largest measured guest-side effect in any
  record. dc56a63 collapsed ~18,800 outlined accessor call
  sites into their callers at source level; reverting it
  priced **+4.09% pooled steps/s, CI [+2.70, +5.49]**
  (SEPARATOR-PRICE). Mechanism (PROFILE-STUDY §2): enlarged
  hot-function bodies raised L1-icache and branch pressure
  on the Cortex-A57. The revert is in the shipped lineage;
  the main cycle that adopted it priced +0.93% pooled vs
  v0.5.0 (MAIN-CYCLE).
- **Against going further:** the shipped USE build already
  inlines ~93% of accessor sites on its own (F1,
  CENSUS-DOSSIER §8: 259,396 read-stub + 66,247 write-stub
  call sites in the shipped text vs ~18,800 surviving
  outlined sites ≈ 7% static). The surviving residue's
  dynamic weight is unmeasured; the dossier's re-scoped
  ceiling for removing it is **at most ~+1%, plausibly ~0**.
  The census's GEN-build accessor shares (34.85% in
  round-1) are an attribution artefact of the instrumented
  build and must never be quoted as shipped cost - the
  original C1 candidate (+5 to +15% estimate) collapsed on
  exactly this point.
- **Status:** the class is harvested. The residue-only tidy
  (always_inline on the recomp_p*/recomp_w* family) is a
  desk change with a small bounded ceiling, not a patrol
  candidate (CENSUS-DOSSIER §8.5-8.6).

### 3.2 The intrinsic hot loops (sub_00191440 and its family) - real mass, no proven lever

> **Note added 2026-12-15 (audit, desk only).** sub_00191440 is
> not intrinsic game work. port/recomp_manual.c (the sub_001910E0
> override) describes it as D3D's make-space wait: it spins while
> the GPU is under 32 KB behind and sleeps on software method 5
> beyond that. Its iteration count measures time the game thread
> spends waiting on the walk, so "the guest paces the frame" (§0)
> partly means "the guest waits on the walk". Earlier runs (not at
> the patrol) put that wait at 13-16% of the game thread
> (src/kernel/xbox_memory_layout.c, src/kernel/nv2a_backend_queue.c).
> Levers exist and are unflown at the patrol: RECOMP_PB_EAGER and
> draft PR #13 (RECOMP_NV2A_ASYNC). The rest of this section still
> applies to the other loops in the family. INFERENCE grade: no
> run has timed it directly.

- **For:** the mass is undeniable and now measured on the
  current lineage: sub_00191440 alone is 26.44% of all guest
  execution volume (main census); the top guest loops
  together (ranks 1, 3, 5, 6, 7, 9, 10) are ~47%. They are
  small bodies with dense memory traffic (27-180 MEM ops
  per body in the dossier's reads) and extreme iteration
  counts. sub_00191440 sits on the D3D produce path (§2.2),
  so its cost is paid on the pacing thread in the produce
  phase specifically.
- **Against:** CENSUS-DOSSIER's verdict stands unrebutted:
  "the guest weight is intrinsic loops, not call overhead…
  do not restructure guest code on this evidence; cheapen
  their accesses and leave the loops alone." Their accesses
  are already inlined in the shipped build (§3.1). What
  remains is the memory traffic itself - the guest
  addresses, the working set, the access order - which is
  the game's own data flow. No record contains a per-loop
  cycle cost (arcs are not cycles), so any loop surgery
  today would be THEORY-guided. The one mechanism claim in
  the records, memory-latency-bound behaviour, is HANDOFF
  grade (§3.5).
- **Status:** no designed lever. This surface is why §4's
  guest-side timer matters: it converts "the loops are the
  mass" into "the produce phase costs X ms/f", which is the
  first form in which a lever could even be scoped.

### 3.3 Residual leaf inlining (chain3 misses) - small, cheap to audit, partly treated

- **For:** four tiny, call-free, high-fan-in leaves carried
  real census weight in round-1 (CENSUS-DOSSIER C4:
  sub_00190FB0 0.83%, sub_00197EF0 0.56%, sub_001916C0
  0.51%, sub_00012A20 0.46%; estimate +0.5 to +1.5% steps/s
  if inlined at all sites). On the main census the three
  survivors still carry sub_00197EF0 0.93%, sub_00012A20
  0.85%, sub_001916C0 0.75% - and the fourth is the proof
  the treatment works as scoped: c716a13 admitted
  sub_00190FB0 to the leaf inliner for its two hot callers,
  and its main-census weight is exactly 0, absorbed into
  sub_001962B0 (cfg changed, x3.26 mass, §2.3).
- **Against:** the remaining three are each under 1% of
  execution volume; call overhead is a fraction of a
  fraction (the dossier's pattern verdict: guest weight is
  loops, not calls). The estimate band (+0.5-1.5%) was
  written against round-1's census and has never been
  priced.
- **Status:** the desk audit that decides it (CENSUS-DOSSIER
  F3: run chain3's criteria against each leaf and record
  the disqualifying rule) has never been run. It is the
  cheapest open item in this census - pure desk, no build,
  no console.

### 3.4 XMM helper residue - the family's share rose; the shipped ceiling is the residue

- **For:** XMM_MEM is now the #1 helper family on the main
  census (8.74% aggregate, up from 5.11% in round-1), and
  its heaviest consumer (sub_001962B0, 96 XMM_MEM + 12
  XMM_STORE static sites in the dossier's read) is a top-5
  guest function. XMM_STORE adds 2.29%.
- **Against:** same F1 discipline as §3.1 - the GEN census
  outlines what the shipped build mostly inlines. F1's
  per-TU read: the heavy TUs' XMM copies are inlined in the
  shipped binary; at least one TU keeps outlined copies
  (1,661 / 604 static sites). The dynamic weight of that
  residue is unmeasured, and the original C2 estimate
  (+1 to +3%) predates F1 and is superseded by it.
- **Status:** bounded by the same residue question as §3.1;
  the unstripped-ELF check in §4 names the residue's TU and
  closes the static half of the question on the next USE
  build at zero console cost.

### 3.5 Memory-path stalls - plausible mechanism, no measurement

- **For:** the only characterisation of the guest thread's
  cost *kind* in the records: "the game thread limits most
  scenes and is memory-latency-bound in recompiled code"
  (Nov 1, run 15, HANDOFF - not coordinator-verified).
  Circumstantial support: every guest memory access in the
  recompiled code goes through a volatile-qualified
  accessor spelling (recomp_types.h forms), which by
  construction blocks the compiler from reordering,
  combining or CSE-ing accesses across one another; the
  hot functions' bodies are memory-op dense (§3.2); GPU
  and resolution are exonerated as pacers (A/B and Nov 5-6
  campaign records), leaving the guest thread's own access
  pattern as the standing explanation for its pace.
- **Against:** there is no stall measurement anywhere - no
  PMU data, no cycle-level profile of any guest function,
  from any session. The volatile spelling is also
  load-bearing for correctness (guest RAM is written by
  other threads and the executor), so "remove the volatile"
  is not a free-standing option; and §3.1's F1 result warns
  that the inlined form's cost is already within a few
  instructions of the proposed alternatives.
- **Status:** THEORY with circumstantial support. It is the
  most likely *kind* of cost inside §3.2's loops and the
  least quantified claim in this census. Do not scope work
  against it until a cycle-level instrument exists (§4).

### 3.6 FP / x87 conversion helpers - small and bounded

- **For:** the conversion family is 1.20% of main-census
  mass in aggregate (cvt_si32 0.62%, frndint 0.39%, fist
  0.19%), up from 0.72% in round-1, and several top guest
  functions are FP-heavy (sub_00195420, sub_00190A30 with
  91 x87_in sites, sub_001957F0, sub_0018F3B0).
  recomp_frndint calls libm floor/ceil/fmod per invocation
  (CENSUS-DOSSIER §3) - a real per-call cost with an
  obvious fast-path shape for the default rounding mode.
- **Against:** the dossier's C3 estimate was under +1%
  steps/s, and nothing since has raised it. The x87-heavy
  functions' weight is their loops (§3.2), not the
  conversion helpers inside them.
- **Status:** a bounded tidy, worth doing only alongside
  other header work; never a headline lever.

### 3.7 Guest waits (FLIPQ space-wait, fence/flip wait) - unmeasured, could be either

- **For:** the guest thread demonstrably waits inside the
  frame: it space-waits when the pushbuffer ring fills
  (FLIPQ, kernel_bridge.c - produce backpressure reaches
  the guest, GAME-THREAD-STUDY §2) and it takes a
  frame-paced fence wait (sub_0018CE50, ISSUE2-FREEZE).
  If FLIPQ waits are material, pipeline depth is a lever;
  the executor's ~123 sleeps/f show the two threads
  hand off constantly.
- **Against:** if the fence wait dominates the guest's
  waiting, it is frame pacing itself - inherent, and
  "fixing" it means changing the game's frame rate target.
  No record totals either wait per frame, so the split
  between "waiting because the pipeline is shallow" and
  "waiting because the frame is done" is unknown.
- **Status:** GAME-THREAD-STUDY's L4 instrument (counters
  on xbox_dispatcher_wait and the FLIPQ wait, totalled per
  [perf] window, one patrol run) is designed and unbuilt.
  It either opens a lever or closes the last unmeasured
  guest bucket.

### 3.8 The PGO profile itself - a guest-speed lever with whole-percent swings

- **For:** profile shape has moved the guest-bound patrol
  by whole percents in both directions: round-2's broad
  harvest priced −2.61% (PGO2 gate b), the main lineage's
  fresh harvest + profile priced +0.93% (MAIN-CYCLE), and
  §3.1's codegen effect travelled with the profile's gen.
  The profile guides layout and inlining for exactly the
  hot guest functions §2 names.
- **Against:** breadth anti-correlates with patrol price
  across three cycles (PROFILE-STUDY §1.2): the broadest
  harvest (3,305 executed) priced worst. The lever is
  real but sign-unstable, and §2.4 shows the current
  lineage's own harvest already deviates from the
  round-1 recipe whose price is proven (two boots,
  transit + idle phases, vs one patrol-dominated boot).
- **Status:** PROFILE-STUDY §4's next-cycle spec (base
  recipe = round-1's verbatim, one boot, stock clocks,
  mandatory harvest-time arc-mass table) is the standing
  remedy and is the project owner's to ratify with the next cycle
  design. This census's §2 tables are the arc-mass tables
  that spec requires, produced after the fact for all
  three existing harvests.

### 3.9 Closed / no-case surfaces (for the record)

- **Preempt checks:** no case (CENSUS-DOSSIER C5). 1-16
  sites per top function; nothing in the arc shapes singles
  them out; thinning a correctness-adjacent check on a
  hunch is the wrong trade.
- **Dispatch lookup (recomp_lookup):** 0.08% of main mass.
  Leave alone.
- **Guest worker pool:** closed (WORKERS-DOSSIER: the
  RECOMP_WORKERS key is a diagnostic; `inline` hangs the
  boot by mechanism). The pool's work is the game's own
  async jobs.
- **Draw count / pushbuffer volume:** the game's scene
  content (~750-800 draws/f, ~237k words/f on the patrol;
  99th is heavy from world geometry). Not reducible from
  the port side without rendering less than the game asks.
- **Native D3D command-list builder** (GAME-THREAD-STUDY
  L6): the one historical proposal that attacks guest
  produce cost directly, with a Nov 1 ceiling estimate of
  15-17% on 99th's game thread, realistic 5-10% (HANDOFF,
  GL-era, predating the deko executor, the campaign
  switches and U16IDX). Largest engineering item in the
  records by an order of magnitude; its ceiling must be
  re-derived from §4's measurements before it is scoped,
  per GAME-THREAD-STUDY's own condition.

## 4. What measurement sharpens the census next

1. **A guest-side segment timer** (the census's central
   gap). Design exists: GAME-THREAD-STUDY §7.1 / lever L4 -
   brackets at the D3D produce entry points (the
   sub_00191440 make-space path, the BEGIN_END producer
   path) and counters at xbox_dispatcher_wait and the FLIPQ
   wait, accumulated per [perf] window, on a probe build in
   the RECOMP_SEGTIME pattern (additive, gate-latched,
   bit-identical when off), one canonical patrol run. It
   produces the three numbers §1 cannot currently state:
   guest logic ms/f, guest produce ms/f, guest waits ms/f.
   **segtime2 does not cover any of this** - see item 2.
2. **segtime2's coverage, stated exactly:** RECOMP_SEGTIME2
   splits the *executor walk's* previously unsplit ~91%
   (method dispatch, shadow settle, VP upload, batching -
   L2L3-DESIGN). It is host-side only and times no guest
   function. Its value to this census is at the boundary:
   with the walk fully split and executor asleep already
   printed per [perf] block, the guest side becomes a
   bounded residual instead of an unbounded one. The
   session is built and staged; it runs when the project owner calls
   it (JSRF low/no console priority, his ruling 2026-11-16).
   Nothing in §2 or §3 waits on it; §1's hole does not
   close when it lands.
3. **Phase-resolved census via the GEN heartbeat tick
   dumps** (new proposal, from §2.4). Every GEN build
   already dumps its `.gcda` chain at heartbeat ticks
   during training (the [pgo] "tick %u dumped" mechanism;
   PGO-CYCLE's flush evidence shows per-tick MDTM windows
   advancing). A harvest protocol that pulls the chain at
   two or more ticks - or equivalently trains one phase per
   boot into separate directories - yields per-phase
   function tables by differencing, and directly localises
   the p32-heavy state §2.4 could not. Assumption to verify
   on first use: tick dumps are cumulative snapshots
   (differencing is valid only then). No new code; a
   harvest-protocol change, foldable into the next cycle
   under PROFILE-STUDY §4's spec.
4. **The unstripped USE `.elf` check** (CENSUS-DOSSIER
   §8.5): on the next USE build, `nm` the ELF before
   elf2nro and name the TU(s) of the surviving outlined
   accessor/XMM copies (the 0x12b9620-class bodies). One
   command, desk-only, closes the static half of the
   §3.1/§3.4 residue question. The dynamic half still
   needs a priced A/B, whose ceiling (≤~+1%) may not
   justify console time - the project owner's call, as the dossier
   left it.
5. **A shared frame counter for SPEED and [perf]**
   (GAME-THREAD-STUDY §7.3): closes the ~4-5 ms/f
   denominator gap in §1.1 so a future budget can be
   stated in one denominator. Small instrument, permanent
   value to every later study.
6. **Per-caller accessor attribution** (CENSUS-DOSSIER
   F5): a GEN variant built so `.gcno` files survive, then
   gcov per-call-site arcs for the accessor family. Only
   worth its build if §3.1's residue line ever reopens;
   listed so the requirement is on record.

## 5. Sources and reproducibility

Records: GAME-THREAD-STUDY.md; PROFILE-STUDY.md;
CENSUS-DOSSIER.md (incl. §8 F1 resolution); P1-SEGTIME.md;
L2L3-DESIGN.md; session-2026-11-13-evening/{AB-99TH.md,
SEPARATOR.md, SEPARATOR-PRICE.md, LEG1.md, LEG4.md,
MAIN-CYCLE.md, STUDY-HARVEST.md, ISSUE2-FREEZE.md};
VPBATCH-TIER1.md; PERDRAW-DOSSIER.md; WORKERS-DOSSIER.md;
~/workspace/jsrf-combine/PGO-CYCLE.md. Nov 1 memory-latency
and command-list-builder figures: memory/2026-11-01.md
(handoff data, flagged HANDOFF wherever used).

New data work: parser and naming scripts run on the LOQ
(WSL) 2026-11-17 against the raw harvest bytes -
`~/gc_parse.py` (per-function rows; validation gates against
all three on-record censuses built in), `~/gc_names.py`
(ident-transfer naming + cross-census deltas), `~/gc_extra.py`
(aggregates); row dumps at `~/gc_rows_{round1,fresh,main}.json`
on the LOQ. Round-1's name map is the surviving
`~/census-final-2026-11-11.json`. The main harvest's
per-function table (§2.2) is reproducible end-to-end from
those scripts and the harvest directory
`~/pgo-harvest-main-2026-11-15` (manifest sha256
b2d9fe3c…, verified at cycle time).

- The flight coordinator, 2026-11-17.
