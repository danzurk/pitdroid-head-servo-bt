#!/usr/bin/env python3
"""
Runner de todos os testes unitarios.
Correr da raiz do repositorio: python tests/run_tests.py
"""
import sys
import unittest
import os

if __name__ == '__main__':
    sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
    loader = unittest.TestLoader()
    suite = loader.discover(start_dir=os.path.dirname(os.path.abspath(__file__)),
                             pattern='test_*.py')
    runner = unittest.TextTestRunner(verbosity=2)
    result = runner.run(suite)
    sys.exit(0 if result.wasSuccessful() else 1)
