#!/usr/bin/env python3
"""Minimal reproduction: ada-gnatdoc-enhancer v0.1.10 cannot qualify a second
Fixed_Matrices instance (CORE-QUAT-001 blocker).

Uses only the official v0.1.10 wheel's library modules and a synthetic
four-file Ada tree; no OpenCV Core sources, GNATdoc output or Core scripts.
Run with the interpreter of an environment where exactly the released wheel
is installed, e.g. .doc-tools/enhancer/bin/python (sha256 a330ad5f...c553).

Expected: both instances (Float32_Matx3x3 and Float64_Matx3x3) are
qualified like the 25 existing vector/matrix instances.
Observed:
  1. Listing only Float32_Matx3x3 (the qualification Core has today):
     discover() -> 'generic instance inventory mismatch'.
  2. Listing both: discover() succeeds, but render() for Float64_Matx3x3 ->
     'unsupported matrix conversion relationship', because render() requires
     every matrix instance to be exactly opencv.core.float32_matx3x3
     (generic_instances.py, render(), lines 219-227 in the v0.1.10 sdist).
There is no qualification-record or configuration input that changes (2).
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
    FILES[f'opencv-core-float{bits}_matx3x3.ads'] = (
        'with OpenCV.Core.Fixed_Matrices;\n\n'
        f'--  Fixed-size 3 x 3 matrix of Float{bits}_Value elements.\n'
        f'package OpenCV.Core.Float{bits}_Matx3x3 is new\n'
        '  OpenCV.Core.Fixed_Matrices\n'
        f'    (Element_Type => Float{bits}_Value,\n'
        '     Row_Count    => 3,\n     Column_Count => 3);\n')


def item(bits):
    return {'package': f'OpenCV.Core.Float{bits}_Matx3x3',
            'template': gi.MATRICES, 'element_type': f'Float{bits}_Value',
            'element_owner': 'opencv', 'dimensions': [3, 3]}


with tempfile.TemporaryDirectory() as directory:
    root = Path(directory)
    for name, text in FILES.items():
        (root / name).write_text(text)
    source = {p.name.lower(): p for p in (_one(root / n) for n in FILES)}

    expected = {'opencv.core.float32_matx3x3': item('32')}
    try:
        gi.discover(source, expected)
        print('1. single qualified matrix instance: accepted')
    except EnhancementError as error:
        print('1. single qualified matrix instance: REJECTED:', error)

    expected['opencv.core.float64_matx3x3'] = item('64')
    found, _ = gi.discover(source, expected)
    print('2. both matrix instances discovered:', sorted(found))
    # render() needs only the template page's file name before it reaches
    # its matrix relationship check; no other native page is consulted.
    native = SimpleNamespace(pages={gi.MATRICES: SimpleNamespace(path=Path('t.html'))})
    try:
        gi.render(found['opencv.core.float64_matx3x3'], source, native,
                  {'opencv.float64_value': (Path('x.html'), 'a'),
                   **{f'{gi.MATRICES}.{m.lower()}': (Path('t.html'), 'b')
                      for m in gi.MEMBERS[gi.MATRICES]}})
        print('3. Float64_Matx3x3 summary: rendered')
    except EnhancementError as error:
        print('3. Float64_Matx3x3 summary: REJECTED:', error)
