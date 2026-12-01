# Universe 0.5.3 integration

This preview is based on the clean PC port 2.2.6 commit
`bc033bc4cff8a5c7bee385f954c78a279d4d2fb6`. It adds the public 0.5.3
Universe features. The experimental Universe tournament implementation is
outside the scope of this preview.

## Build and tests

Follow the project README to configure ReXGlue and generate the game code
locally from your own disc. Run the port's normal Windows build. All inputs
used for recompilation and the generated output are local to the build.
The native adapters use reviewed templates filled from the local ReXGlue
output at build time. If that output changes, the checksum check stops the
build and identifies the adapter that needs review.
The settings menu uses the existing fallback artwork. Title and show art
use the local game or installed mod resources where available. As a result,
some logos and missing portraits may look different from the standalone beta.

From a Visual Studio developer shell with Python and the C++ tools available:

```powershell
python port/tools/tests/check-match-order.py
python port/tools/tests/check-match-stakes.py
python port/tools/tests/check-direct-match-preview.py
```

The direct-preview test needs the locally generated files. None of the tests
launch the game.

## Gameplay review

- Open an existing Universe save and a new save. Review the use of
  `.universe` data before accepting any migration from the standalone beta.
- Edit a brand roster, change a show and edit a division. Check both the new
  settings and the existing ranking and roster screens.
- Edit, reorder and simulate matches on weekly and PPV cards. Check match
  positions, title and contender stakes, and the resulting rankings.
- Use Play As on a singles match and a 2 vs. 2 tag match. In the tag match,
  test selecting a controller, turning Control Partners on and tagging in.
- Compare overlapping rules with the current port before merging each feature.

Original Universe contributions in this pull request are covered by the MIT
license in `port/src/universe/LICENSE`. Existing notices remain with the
components they cover.
