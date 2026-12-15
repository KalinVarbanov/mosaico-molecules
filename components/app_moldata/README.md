# app_moldata

The molecule catalogue as constant C data in flash: `mol_catalog[]` and
`mol_catalog_count` (`include/mol_data.h`). No dependencies.

Each record holds the PubChem 3D conformer (1/1000 Å), the 2D depiction,
bonds with orders, element counts, catalogue groups and every English text
already formatted for display (facts, history, structure cards).

## Regenerate

1. `tools/pubchem/molecules_src.py`: the list of molecules and their texts.
2. `python tools/pubchem/build_molecules.py`: downloads PubChem records (cached
   in `tools/pubchem/pubchem_cache/`, not committed), analyses rings and
   functional groups (`analyze_structure.py`) and writes `data/molecules.json`.
3. `python tools/gen_moldata.py`: writes `mol_data.c`.
4. Rerun `../app_molecules/tools/gen_fonts.py` if a text adds new characters,
   then the render test (it reports any missing glyph).

PubChem data is in the public domain.
