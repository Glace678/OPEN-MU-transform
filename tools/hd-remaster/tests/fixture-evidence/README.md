# TEST FIXTURE A/B (not original game assets)

Two procedurally constructed measurement fixtures are generated in a new scratch
directory. They exercise the actual native `MuHDRemaster` baker and
`mu_hd_asset_probe` production-loader entry points, then render the original
fixture bytes and baked outputs under one shared Blender camera. The PNG here
is a reduced contact sheet. In every pair the stock fixture is on the left,
the native remaster is on the right.

- **A:** three separate modular BMDs sharing a four-keyframe Player skeleton,
  with two true open module interfaces, a capped hemispheric helmet, and
  paired 90° shoulder plates. The upper/lower exposed casing ends are capped;
  each shared interface edge is used by one face per module.
- **B:** a three-slot synthetic creature with an RGB body, a black-backed RGB
  eye texture, and bilateral translucent wings with cutout holes.

To regenerate (with Blender 4.3.2, Python Pillow/NumPy and the two compiled client
tools; Linux Mesa SDL offscreen):

```sh
python3 tools/hd-remaster/tests/native_samples.py \
  --cli /path/to/MuHDRemaster \
  --probe /path/to/mu_hd_asset_probe \
  --blender blender \
  --full-hd \
  --keep /path/to/new-test-fixture-output
```

The output directory must not already exist. It retains the eight paired
previews (1920×1080 with `--full-hd`; 960×540 by default for fast CTest),
the labeled contact sheet, short native logs, and the numerical
report. The eye test requires every measured matte pixel to be exactly RGB 0,
not just visually dark. Hard-rim angles use the two authored corner normals per
edge endpoint; soft continuity uses the p95 change in geometric face normals
and neighboring vertex shading normals, plus mean error from a known radial
normal on the cylindrical strip. Without `--keep` work goes into a disposable directory. Use
`--no-visual` for the same native contract and cache assertions without
Blender rendering. The ruler checks and image gates are engineering tests,
not original game art coverage or visual approval.
