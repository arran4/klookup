# MangaBaka format and presentation choices

The provider defaults to **All formats**, including novels. In Settings →
Providers, select MangaBaka to show its options. Uncheck All formats and choose
one or more formats; selecting none also means All. Apply/OK saves the selection,
while Cancel discards drafts. Other providers have no MangaBaka controls.

The optional `SearchProviderOptions/1.0` settings interface keeps this UI owned by
the provider. KConfig stores only nonsecret format identifiers in
`Provider-mangabaka/Formats`. Provider roots take applied changes; each search clone
snapshots them for pagination and detail requests for that tab's lifetime.
Existing searches are not reinterpreted after a settings change.

Verified 2026-10-28 against the [current OpenAPI schema](https://mangabaka.org/api.json)
and live public endpoint: `/v2/series/search` accepts an optional array-valued
`type` with `manga`, `novel`, `manhwa`, `manhua`, `oel`, `other`. Multiple formats
use repeated parameters, for example `type=novel&type=manhwa`; omit `type` for All.
Live requests using `type=novel` and `type=novel&type=manga` returned HTTP 200 with
appropriately different result counts. Bracketed `type[]` and comma-separated
values returned HTTP 400. Pagination rebuilds the original query with the same
format snapshot; it does not follow or trust arbitrary next URLs.

Known types display as Manga, Novel, Manhwa, Manhua, OEL and Other. The exact
upstream value remains in additional information and the typed Format field.
Unknown/new upstream types remain visible verbatim under All formats; invalid
saved filter values are ignored rather than silently hiding the catalogue.
MangaDex is unchanged.

Deterministic tests cover no filter, supported combinations and wire parameters,
page continuity, clone snapshots, Apply/Cancel/reload, clearing the filter, invalid
saved choices, every documented label, a novel and an unknown future type. Live
API checks supplement, not replace, those fixtures.

## Default tag weight in the presentation

In Configure KLookup → Providers → MangaBaka, find **Default tag weight**
beside Presentation. Choose **Recurrent+** to show recurring, defining and
core tags when opening new MangaBaka results. Core, Defining+, Incidental+
and All are alternative thresholds. Unweighted tags, implied tags and spoiler
visibility remain separate controls. Apply or OK saves the choice; Cancel
does not. Only MangaBaka currently has these relevance tiers, so the setting
does not appear for unrelated providers.

**Inherit display default** follows the existing global preference (Defining+
if none is saved), without changing other saved MangaBaka preferences. The
setting changes presentation, not the provider's search requests or formats.
In the result view, tag-tier buttons remain temporary overrides; the Display
Preferences section at the bottom also offers saving current preferences as
the MangaBaka or global default, clearing the provider default, and resetting
a temporary result override. An existing result override still takes priority
until reset; new results use the saved threshold.
