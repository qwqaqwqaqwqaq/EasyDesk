import unittest
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent.parent / "scripts"))
from derive_credentials import derive_credentials


class DeriveCredentialsTest(unittest.TestCase):
    def test_golden_vector_matches_cpp(self) -> None:
        creds = derive_credentials("alice", "secret123")
        self.assertEqual(creds["network_name"], "ed-cb58d966435d1f91e8046311")
        self.assertEqual(creds["network_secret"], "479341d677508374a8fc467bccc5a121")
        self.assertEqual(creds["host_api_user"], "easydesk")
        self.assertEqual(creds["host_api_pass"], "f96b4b512a222c8cafb1c1706d74a69d")

    def test_whitespace_trim_and_validation(self) -> None:
        self.assertEqual(
            derive_credentials("  alice  ", "secret123"),
            derive_credentials("alice", "secret123"),
        )
        with self.assertRaises(ValueError):
            derive_credentials("   ", "secret123")
        with self.assertRaises(ValueError):
            derive_credentials("alice", "")


if __name__ == "__main__":
    unittest.main()
