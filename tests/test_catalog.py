import unittest
from scripts.catalog import record, rows
class CatalogTest(unittest.TestCase):
    def test_valid(self):
        self.assertEqual(record("a","A","star",360,0,2,"test")["ra"],0)
    def test_invalid(self):
        for d in ("nan","inf","",-1,0):
            self.assertIsNone(record("a","A","star",0,0,d,"test"))
        self.assertIsNone(record("a","A","star",0,91,2,"test"))
    def test_csv(self):
        self.assertEqual(list(rows(b"a,b\n1,2\n")), [{"a":"1","b":"2"}])
