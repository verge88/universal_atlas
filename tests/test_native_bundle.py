import csv
import tempfile
import unittest
from pathlib import Path
from scripts.verify_native_bundle import verify

class NativeBundleTests(unittest.TestCase):
    def test_all_required_sources_are_mandatory(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            catalog = root / "catalog.tsv"
            sources = [
                ("star", "HYG v4.1 / Astronexus", 10_000),
                ("planet", "NASA Exoplanet Archive PSCompPars", 1_000),
                ("galaxy", "DESI DR1 / stellar_mass_emline", 100),
                ("galaxy", "SDSS DR17 / SpecObjAll", 100),
                ("star", "ESA Gaia DR3", 1_000),
            ]
            with catalog.open("w", newline="", encoding="utf-8") as stream:
                stream.write("UA-CATALOG-1\tid\tname\tkind\tra_deg\tdec_deg\tdistance_pc\tsource\tnote\n")
                writer = csv.writer(stream, delimiter="\t")
                i = 0
                # The format version is part of the first header field, not a record.
                for kind, source, count in sources:
                    for _ in range(count):
                        i += 1
                        writer.writerow([f"id-{i}",f"object-{i}",kind,10,20,100,source,""])
            manifest = verify(catalog, root)
            self.assertEqual(manifest["total_records"], 12_200)
            self.assertFalse(manifest["runtime_network_required"] is True)
            self.assertTrue((root / "catalog-status.txt").is_file())

    def test_missing_survey_fails_release(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            catalog = root / "catalog.tsv"
            catalog.write_text("UA-CATALOG-1\tid\tname\tkind\tra_deg\tdec_deg\tdistance_pc\tsource\tnote\n",
                               encoding="utf-8")
            with self.assertRaises(RuntimeError):
                verify(catalog, root)

if __name__ == "__main__":
    unittest.main()
