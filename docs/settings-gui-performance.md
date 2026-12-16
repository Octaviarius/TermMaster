# SET-41. Settings GUI performance specification

Implementation stages 0–7 completed on 2026-12-16. The [acceptance run](settings-gui-results.md)
is recorded. Acceptance remains open for missed latency targets.
The [roadmap](roadmap.md#set-41-settings-gui-performance) tracks progress.
The baseline is dev 1c3bc33, including SET-40. All stages belong to
`codex/SET-41-settings-gui-performance`. Verify and commit each stage separately.

## Objective and evidence

Reduce the time until a usable settings page appears. Keep first visits,
switches, input and Apply responsive. Preserve the approved two-level
navigation, separate Application, Workspace, Session and Terminal windows,
[form contract](settings-forms.md) and [runtime settings ownership](configuration-service.md).

Use the [native measurements](settings-performance.md) as the starting point.
The [diagnostic experiments](settings-performance.md#cost-attribution) removed
functionality temporarily. Their times are estimates of avoidable work.
Inclusive timings overlap.

| Observed work on the reference host | Decision |
| --- | --- |
| 290 families, 146.81 ms for first pitch classification, 590 size hints and 133.50 ms for warm measurements | Remove exhaustive font work from opening |
| Native serial fallback icon, 26.87 ms to initialize the unavailable port field | Reuse style-dependent icons |
| 710 / 501 / 476 / 479 descendant widgets by scope, four terminal forms for two pages | Separate registration, draft creation and view creation |
| Application recreates four schemas in 5.35 ms and spends 15.54 ms in editor factories | Reuse immutable descriptors and defer factories |
| Repeated page filtering during registration, 18.95 ms in visibility passes on a slow clear | Index once and apply visibility differences |
| Application model reloads total 0.42 ms | Measure edit, validation, preview and Apply separately before adding complexity |

The existing YAML format, Qt Widgets architecture, editor factory API and
connection semantics remain unchanged. Core owns shared forms, App owns
navigation and persistence, SerialTerminal owns port presentation. Shared
form changes also apply to processor properties and Lineflow.

## Target lifecycle

```mermaid
flowchart TD
    Schema[Immutable schema] --> Metadata[Page and variant metadata]
    Metadata --> Search[Search index and navigation]
    Search --> Selection[Selected page and variant]
    Selection --> Draft[Create draft on first use]
    Settings[Live settings scope] --> Draft
    Draft --> Active[Active schema fields]
    Active --> View[Create missing editors in layout order]
    View -->|valid input or editor error| Draft
    Draft -->|explicit Apply| Check[Validate and check conflicts]
    Check --> Patch[Scoped Settings patch]
    Patch --> Persist[App persistence and runtime updates]
```

Registration must not instantiate editors, enumerate fonts or start device
inventory. A page may have metadata alone, a model without a view, or a model
and view. A model request from an existing caller may initialize that model.
Search and help use metadata. Visiting a page attaches its view once.
Each created editor stays attached to its own field until dialog destruction.
Retained state is bounded by the visited pages, variants and declared fields
of the current dialog. Closing the dialog releases all drafts and editors.

## Delivery stages

### 0. Establish a reproducible baseline

Extend [SettingsProfile](../tools/benchmarks/ApplicationProfile/SettingsProfile.cpp)
before changing production behavior. Run identical probes on the baseline and
candidate. Separate first process use, reopen, first page visit and revisit.
Add first and second font popup, font filter changes, both variant mechanisms,
a search that selects an unvisited page, edit, Reset, Apply, Cancel and close.
Record synchronous handler time, first relevant paint and time until the
requested controls and results are usable. A placeholder paint cannot satisfy
a completed operation. Include any deferred work and monitor idle callbacks.

Count schema compilations, models, forms, editor factory calls, font queries,
delegate measurements, icon requests, filter passes, row changes, validation,
preview updates and live objects after close. Collect detailed traces separately
from user-visible timings. Verify the selected page, available choices, field
values and search results in every scenario. Keep reports free of setting values,
device identities and terminal contents.

### 1. Font selector

Change [FontFamilyEditor and its delegate](../src/Core/src/Gui/Settings/SettingsWidgetRegistry.cpp).
Show the configured family immediately. Defer the full list and sample work
until needed. Support keyboard navigation and opening by keyboard or mouse.
Skip fixed-pitch queries for All fonts. Classify on demand for the other
filters and reuse results across dialogs. Avoid full-list sizeHint scans in
both explicit popup sizing and implicit Qt layout. Limit initial work to
visible samples and reuse measured sizes.

Keep caches bounded and owned by the relevant GUI component. Invalidate family
and classification data when the font database changes. Include effective UI
font, family, style and screen metrics in measurement validity. Check DPI
changes, unavailable and filtered families, selection, clipping, focus and
readable sample text. No opening or unrelated edit may scan all sample metrics.
Measure first popup and first filter change separately to detect shifted stalls.

### 2. Serial port presentation

In [PortModel and PortSelector](../src/SerialTerminal/src/Gui/Serial/PortSelector.cpp)
reuse standard icons by icon kind and active style. Invalidate on relevant
theme, palette or style changes and refresh affected decorations. Keep existing
SVGs, classification, unavailable-port indication, selection and caret behavior.
GUI resources stay on the GUI thread. Hidden unvisited variants must never
start inventory. Avoid repeated inventory work for hidden visited selectors
where possible. Resume with fresh data on activation and drain owned workers
on destruction.

Verify repeated decoration requests reuse the icon, including after a filter
clear, and a style change obtains a fresh one. Test empty, unavailable and
changing synthetic inventories. Recheck field initialization, opening,
Connection visits and clearing baud. No device opens or settings changes.

### 3. Immutable descriptors and page registration

Separate page metadata from model and widget pointers in
[SettingsDialog](../src/App/src/Gui/Settings/SettingsDialog.cpp). Retain stable
IDs, category, label, description, order, schema, scope binding and optional
variant descriptors. Reuse compiled App resource schemas across openings.
Use existing registered type schemas. Scope plugin metadata to its registration
lifetime. Invalidate on provider replacement and relevant language changes.

Precompute field lookup, display order, group membership and discriminator
membership once per immutable schema where needed. Keep descriptor checks,
widget identifiers, options, type inference and unknown-editor diagnostics.
Never infer widgets from field names. Register all pages before the first
selection and filter pass. Preserve initial page, help topics and dialog size
without constructing hidden forms to calculate geometry.

### 4. Search and visibility

Build case-insensitive search metadata once per descriptor. Include category,
page title and description, group ID and title, field key, title, description
and path. Maintain direct page-to-tree lookup. A query must not rebuild search
strings, traverse the tree once per page or construct all matching forms.
Use the active type and active schema branch. Resolve unvisited discriminators
from the current scope and schema default without opening an editor.

Keep the selected page if it matches. Otherwise show the first result or the
empty state. Materialize only the selected result. Apply the latest query on
first display and on variant changes. Preserve drafts, focus and expansion
where applicable. Update rows in stable layout order, independent of QHash
iteration. Call setRowVisible only for real changes and update each group's
visibility once. Skip identical queries when selection and active metadata
are unchanged. Keep typing immediate without a fixed debounce.

Verify partial words, group titles alone, paths, no match, clear, hidden
branches and unvisited results. Count zero row changes on a repeated identical
filter. Compare default and deterministic hash seeds with scope order held fixed.

### 5. Lazy pages and editor lifecycle

Create only the selected page's form on opening. Cache visited pages within
the dialog. Preserve the existing pageModel, selectPage, help, search, Reset
and error navigation behavior. A model-only request must not create QWidget
children. Revalidate borrowed targets on first access. Clean unseen pages use
current values. Keep conflict baselines for edited drafts and terminal identity.

Create expensive command, logging, layout, favorites and preview editors only
when their page is needed. Prevent hidden preview rendering and duplicate
sample work during initial layout. Refresh the latest context once on return.
Do not start hidden services or schedule construction of all pages after show.
Keep labels, icons, tab order, scrolling, control widths, reset spacing, initial
geometry and screen bounds stable. Verify one initial page form per scope,
zero factories for unvisited pages and no repeat construction on revisit.

### 6. Variants

Two mechanisms require distinct lifetimes. Both use stable IDs and retain
visited editors, including text that cannot yet be represented as a QVariant.

| Contract | Root oneOf | Connection page type |
| --- | --- | --- |
| Schema | One compiled schema and discriminator | One registered schema per type |
| Draft | One model for common and branch values | Independent draft and model per visited type |
| First display | Common fields and active branch | Selected type only |
| Switch | Apply field membership differences | Select the retained form or create it once |
| Apply | Validate active projection and clean local inactive fields | Commit only the selected type through TerminalController |

For [oneOf](settings-forms.md#discriminated-variant-forms), retain common rows
and rows shared by several branches. Insert newly needed rows in schema order
and hide departing rows. Preserve inactive drafts, errors and plugin leases.
Only active errors block Apply. Missing selectors follow the declared default
or first branch. Unknown or mistyped selectors stay invalid until corrected.
Keep inactive inherited and unknown values intact. Remove recognized inactive
local fields only under the existing Apply rules. Detect selector and ownership
conflicts even for unvisited branches.

For [terminal types](../src/App/src/Gui/Terminal/TerminalController.cpp), capture
the original type, object identity and conflict baseline when opening. Register
all choices without creating their forms. Keep the existing per-type draft
isolation, even when two types share a path with different defaults. Switching
must not write the session, stop a connection or discard dirty controls.
Only successful explicit application of a type change follows the established
stop and replacement path. Cancel leaves the original terminal untouched.

Test A → B → A and Serial → Console → Socket → Serial with valid and invalid
drafts, shared fields, Reset, filtering, external changes, Apply and Cancel.
Assert one factory call per first-needed editor, no additional calls on return,
no inactive errors blocking Apply and no plugin unload with live editors.
Record first switch and revisit times independently.

### 7. Draft updates, validation and Apply

Use [SettingsFormModel](../src/Core/src/Gui/Settings/SettingsFormModel.cpp)
as the draft owner. Read effective values through the existing scope. Preserve
explicit overrides equal to inherited values, null versus absent, removal,
read-only fields and late parent changes. Track changes in inherited sources
even when the effective value is masked. Refresh only affected clean models
and preserve dirty drafts and pending persistence retries.

Trace repeated scans in isDirty, isActive, error mapping and context assembly.
Avoid duplicate validation, label resets, refiltering and preview refreshes
for one logical edit or reload. Changes to ordinary values should not trigger
visibility passes unless applicability changes. Keep immediate editor errors,
full active Draft 7 validation for cross-field constraints and final validation
of the merged document. No stale validation may permit Apply.

Preserve per-model atomic patches, concurrent edit checks, derived-before-base
ordering and the existing App save boundary. Validate relevant targets before
writing. Reveal the failing page and field even under a filter. Exercise
persistence failure, retry, scope replacement and plugin teardown. The existing
sequence of page patches does not guarantee a single transaction across pages.
Changing that transaction boundary is outside SET-41.

### 8. Acceptance and reporting

Use the [SET-40 comparison protocol](settings-performance.md#comparison) on
Windows x64, Qt 6.12.0, MSVC Release, native windows at 100% scaling. Run six
alternating process pairs, four cycles each, with isolated application data
and synthetic disconnected terminals. Keep the first cycle separate. Compare
like-for-like page IDs, queries, variants, styles, font inventories and plugin
sets. Record material differences in the environment. Report counts, p50,
p95, handler and paint times, cold ranges and first-use outliers per operation.
Compare semantic results across revisions. Widget counts are expected to fall.

| Operation | SET-40 p50, ms | SET-41 target p50, ms |
| --- | ---: | ---: |
| Application first open per process | 421.89 | < 100 |
| Application reopen | 220.16 | < 50 |
| Workspace reopen | 204.14 | < 70 |
| Session reopen | 193.00 | < 70 |
| Terminal reopen | 242.96 | < 70 |
| Page switch per scope, first and repeat separately | 5.81–10.54 | < 8 |
| Search per character per scope | 2.44–3.09 | < 3 |
| Clear font or baud, each query and scope separately | 4.86–26.79 | < 8 |

These are engineering goals for the reference host. Evaluate new operations
against the stage 0 baseline, especially first popup, first variant visit,
Apply and close. Investigate reproducible tail regressions even when medians
improve. Report missed targets explicitly and keep acceptance open until
resolved or revised with supporting evidence. Avoid machine-specific timing
assertions in functional CI. Enforce construction, invalidation and lifecycle
invariants with deterministic tests.

Run affected Debug and Release tests for settings, schemas, forms, App,
workspace, session, terminal plugins, Lineflow and processor properties.
Run the full configured Release suite. Use native visual checks at 100%, 125%,
150% and 200% against the [approved references](settings-forms.md#contextual-settings-acceptance).
Verify keyboard navigation, popup sizing, Unicode names, selection contrast,
reset alignment, preview fidelity and resizes. Exercise close during queued
updates and repeated open/close cycles. No retained dialog widgets, workers
or plugin leases may accumulate. Record results and limitations in the
[performance report](settings-performance.md) before closing the milestone.
