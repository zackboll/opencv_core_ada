#!/usr/bin/env python3
"""Reproduction: ada-gnatdoc-enhancer v0.1.10 reads a formal package as an
instantiation (CORE-QUAT-001-R2 publication limitation).

Uses the released wheel's library modules and the two generic specifications
of this repository. Run with the interpreter of an environment where exactly
the released wheel is installed:

    .doc-tools/enhancer/bin/python \\
        docs/quaternion-qualification/enhancer-0.1.10-formal-package-repro.py

A generic package whose formals include "with package M is new
OpenCV.Core.Fixed_Matrices (...)" declares no instance. discover() matches
"package M is new" anywhere in the specification and then requires the whole
file to be a single instantiation.
"""
from importlib.metadata import version
from pathlib import Path

from ada_gnatdoc_enhancer import generic_instances as gi
from ada_gnatdoc_enhancer.errors import EnhancementError
from ada_gnatdoc_enhancer.inventory import _one

assert version('ada-gnatdoc-enhancer') == '0.1.10', version('ada-gnatdoc-enhancer')

SOURCES = Path(__file__).resolve().parents[2] / 'src'

for name in ('opencv-core-generic_matrix_vector_products.ads',
             'opencv-core-generic_quaternions.ads'):
    package = _one(SOURCES / name)
    try:
        gi.discover({name: package}, {})
        print(f'{package.name}: accepted')
    except EnhancementError as error:
        print(f'{package.name}: REJECTED: {error}')
