Quackapella factory preset recipe adaptation
============================================

Source project: DuckDSP/quackapella
Source file: crates/quack-dsp/src/presets.rs
Upstream license: GNU GPL version 3.0 or (at your option) any later version
Upstream: https://github.com/DuckDSP/quackapella

The Talking Head recipe table in Source/Processor.cpp is a C++ adaptation of
the upstream factory-preset relationships for hard tuning, robot treatment,
four-part harmony, and vocoder tone. The parameter mappings and levels were
rewritten and rebalanced for VoxGarden's DSP and controls. The Rust engine,
plugin framework, and runtime code were not copied.

Copyright for the upstream material remains with its respective authors.
The adapted preset material is distributed under GPL-3.0-or-later; see
LICENSE-GPL-3.0.txt. It is combined with VoxGarden under AGPL-3.0 as permitted
by section 13 of GPLv3. This notice does not change the license of the rest of
the VoxGarden codebase.
