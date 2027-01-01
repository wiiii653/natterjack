# Golden project fixtures

These files record the project format written by each released FreeBirth era.
Each fixture was written by the real encoder of its release, not recreated by
hand. The expected file beside it is the result of loading the fixture with the
unchanged 1.1.0-beta.1 decoder, saving it with the current encoder and replacing
only `appVersion` with `"0.0.0"`.

| Fixture | Written by | Schema | Contents |
| --- | --- | --- | --- |
| `schema1.fbproj` | tag `0.3.0` | 1 | Six-field steps, no effects or automation |
| `schema2.fbproj` | tag `0.4.0` | 2 | Swing, seed, ten-field steps, effects and automation |
| `schema3.fbproj` | tag `0.5.0` | 3 | Song with 16 scenes and 16 MIDI assignments |
| `schema4.fbproj` | tag `0.7.0` | 4 | Resolution, shifted and protected steps, scene steps and carry |
| `schema5.fbproj` | tag `0.8.0` | 5 | Sound layers and 13 bus controls |
| `schema6.fbproj` | tag `0.10.0` | 6 | Five sample assignments and their collected WAVs |
| `schema7.fbproj` | tag `0.12.0` | 7 | Four-lane synth voicings and sample assignments |
| `schema7-rc1.fbproj` | tag `1.0.0-rc.1` | 7 | The 1.0 release candidate with different values |
| `schema8.fbproj` | this branch before C1 | 8 | 16 banks with null defaults, patterns on pages 2-4, 23 scenes, long and short lock steps and track sends |
| `schema9.fbproj` | this branch E1 encoder | 9 | Crunch on Acid A and Acid B (Acid B with mix 0), inherited sample assignments and page-4 patterns |
| `schema9-chip.fbproj` | this branch E2 encoder | 9 | Varied chip voice settings on Acid A and Acid B plus the E1 Crunch, sample and page-4 content |
| `schema10.fbproj` | the F1 encoder, before 1.3 | 10 | The chip fixture with the song off and motion for every control: all 14 on Acid A, steps beyond the pattern length, a pattern with motion but no notes, and both kits |

To make a fixture, the tag was checked out in a temporary `git worktree`
outside the repository and built as an engine-only Release library. A small
scratch generator linked to that library filled every field available in the
schema with non-default, varied values (including every lane, bank and step),
assigned original short generated WAVs where the version supports samples, and
called that release's `Project::save`. The schema 8 fixture was made the same
way against this branch before the decoder changed. The schema 9 fixtures were
written by the E1 and E2 encoders. Schema 9 is frozen since 1.2.0, so do not
regenerate them. Schema 10 is frozen with 1.3.0. Keep its original F1 fixture,
including the development version in its `appVersion` field. The temporary
worktrees and build trees were removed after generation.

Each schema 6 to 10 fixture shares the `FreeBirth Samples` folder beside the
documents. Its five small 8 kHz original WAVs have content-derived numeric names
and are referenced by the fixture's `assetReferences`. The expected files for
schemas 1-5 naturally use schema 5, schema 6 uses schema 6, schema 7 and
`schema7-rc1` use schema 7, schema 8 uses schema 8, schema 9 uses schema 9 and schema 10 uses schema 10.

The tests compare the loaded project with the loaded expected file and compare
the re-saved bytes after normalising `appVersion`. Do not regenerate these
files or edit the `.expected` files merely because the encoder or `appVersion`
changed; update them only for a deliberate, reviewed format or fixture change.
