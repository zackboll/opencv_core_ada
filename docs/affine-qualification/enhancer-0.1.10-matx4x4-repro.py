#!/usr/bin/env python3
"""CORE-AFFINE-001: ada-gnatdoc-enhancer v0.1.10 also rejects 4 x 4 instances.

Companion to the CORE-QUAT-001 reproduction. It uses only the released wheel's
library modules and a synthetic Ada tree: no Core sources, GNATdoc output or
Core scripts. It shows that the matrix restriction is on the package name,
dimensions and element type together, so a correction admitting only a
Float64 3 x 3 instance would not be sufficient.
Run with .doc-tools/enhancer/bin/python.
"""
import tempfile
from importlib.metadata import version
from pathlib import Path
from types import SimpleNamespace

from ada_gnatdoc_enhancer import generic_instances as gi
from ada_gnatdoc_enhancer.errors import EnhancementError
from ada_gnatdoc_enhancer.inventory import _one

assert version('ada-gnatdoc-enhancer') == '0.1.10', version('ada-gnatdoc-enhancer')

FILES = {
    'opencv.ads': 'with Interfaces;\npackage OpenCV is\n'
                  '   subtype Float32_Value is Interfaces.IEEE_Float_32;\n'
                  '   subtype Float64_Value is Interfaces.IEEE_Float_64;\n'
                  'end OpenCV;\n',
    'opencv-core.ads': 'package OpenCV.Core is\nend OpenCV.Core;\n',
    'opencv-core-fixed_matrices.ads':
        'generic\n   type Element_Type is private;\n   Row_Count : Positive;\n'
        '   Column_Count : Positive;\npackage OpenCV.Core.Fixed_Matrices is\n'
        '   subtype Row_Index is Natural range 0 .. Row_Count - 1;\n'
        '   subtype Column_Index is Natural range 0 .. Column_Count - 1;\n'
        '   type Matrix is array (Row_Index, Column_Index) of Element_Type;\n'
        'end OpenCV.Core.Fixed_Matrices;\n',
}
for bits in ('32', '64'):
    FILES[f'opencv-core-float{bits}_matx4x4.ads'] = (
        'with OpenCV.Core.Fixed_Matrices;\n\n'
        f'--  Fixed-size 4 x 4 matrix of Float{bits}_Value elements.\n'
        f'package OpenCV.Core.Float{bits}_Matx4x4 is new\n'
        '  OpenCV.Core.Fixed_Matrices\n'
        f'    (Element_Type => Float{bits}_Value,\n'
        '     Row_Count    => 4,\n     Column_Count => 4);\n')

with tempfile.TemporaryDirectory() as directory:
    root = Path(directory)
    for name, text in FILES.items():
        (root / name).write_text(text)
    source = {p.name.lower(): p for p in (_one(root / n) for n in FILES)}
    expected = {
        f'opencv.core.float{bits}_matx4x4': {
            'package': f'OpenCV.Core.Float{bits}_Matx4x4',
            'template': gi.MATRICES, 'element_type': f'Float{bits}_Value',
            'element_owner': 'opencv', 'dimensions': [4, 4]}
        for bits in ('32', '64')}
    found, _ = gi.discover(source, expected)
    print('discovered:', sorted(found))
    native = SimpleNamespace(pages={gi.MATRICES: SimpleNamespace(path=Path('t.html'))})
    for key in sorted(found):
        bits = key.split('float')[1][:2]
        targets = {f'opencv.float{bits}_value': (Path('x.html'), 'a'),
                   **{f'{gi.MATRICES}.{m.lower()}': (Path('t.html'), 'b')
                      for m in gi.MEMBERS[gi.MATRICES]}}
        try:
            gi.render(found[key], source, native, targets)
            print(f'{key}: rendered')
        except EnhancementError as error:
            print(f'{key}: REJECTED: {error}')
