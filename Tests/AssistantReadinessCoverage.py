"""Probe every audited engine feature through the read-only assistant bridge."""
import argparse
import csv
import json
from pathlib import Path
import sys
from unittest.mock import patch

root = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(root / "Tools/assistant_knowledge"))
import bridge_server


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--database", type=Path, required=True)
    parser.add_argument("--output", type=Path, required=True)
    args = parser.parse_args()
    with (root / "docs/FEATURE_MATRIX.csv").open(encoding="utf-8-sig", newline="") as matrix:
        features = {row["feature_id"]: row for row in csv.DictReader(matrix)}
    questions = json.loads((root / "Tests/assistant_knowledge/readiness_questions.json").read_text(encoding="utf-8"))
    if features.keys() != questions.keys():
        raise ValueError(f"Feature and question IDs differ: {sorted(features.keys() ^ questions.keys())}")
    rows = []
    for feature_id, question in questions.items():
        # Record conversational fallbacks without starting a model or sending a request.
        with patch.object(bridge_server, "urlopen", side_effect=OSError("offline audit")) as fallback:
            reply = bridge_server.process_chat({"messages": [{"role": "user", "content": question}]},
                                               root, args.database.resolve())
        answer = reply["answer"]
        if fallback.called:
            status = "Missed engine question"
        elif "[Source:" in answer:
            status = "Cited answer; review relevance"
        else:
            status = "No cited answer"
        rows.append(dict(feature_id=feature_id, subsystem=features[feature_id]["subsystem"],
                         question=question, status=status, answer=answer))
    args.output.write_text(json.dumps(rows, indent=2) + "\n", encoding="utf-8")
    for status in sorted({row["status"] for row in rows}):
        print(status, sum(row["status"] == status for row in rows))


if __name__ == "__main__":
    main()
