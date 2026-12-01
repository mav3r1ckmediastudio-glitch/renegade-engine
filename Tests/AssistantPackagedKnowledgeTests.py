"""Simulates the exact Git-free KnowledgeSource + SQLite layout in a ZIP."""
from __future__ import annotations

import argparse
import json
import shutil
import sqlite3
import sys
import tempfile
from pathlib import Path
from contextlib import closing


def main():
    parser=argparse.ArgumentParser()
    parser.add_argument("--repo",type=Path,required=True)
    parser.add_argument("--output",type=Path,required=True)
    args=parser.parse_args()
    repo=args.repo.resolve()
    args.output.mkdir(parents=True,exist_ok=True)
    sys.path.insert(0,str(repo/"Tools"/"assistant_knowledge"))
    import knowledge
    import bridge_server
    import package_source_identity

    with tempfile.TemporaryDirectory(dir=args.output,prefix="packaged-kb-") as temp_name:
        temp=Path(temp_name)
        index=temp/"qa-knowledge.sqlite"
        knowledge.build(repo,index,repo/"Tools/assistant_knowledge/facts.json",
                        repo/"Tools/assistant_knowledge/legacy_guides.json")
        source=temp/"KnowledgeSource"
        source.mkdir(parents=True)
        database=temp/"BUILD"/"assistant_knowledge.sqlite"
        database.parent.mkdir(parents=True)
        shutil.copy2(index,database)
        with closing(sqlite3.connect(index)) as db:
            evidence=db.execute("SELECT evidence FROM facts WHERE authority='source_verified'").fetchall()
        source_files={"docs/FEATURE_MATRIX.csv"}
        for (raw,) in evidence:
            for proof in json.loads(raw):
                source_files.add(proof["path"])
        # Existing guides must survive packaging too, not only the new river cards.
        def collect(value):
            if isinstance(value, dict):
                for key in ("path", "manual_path", "receipt_path"):
                    relative = value.get(key)
                    if isinstance(relative, str) and (repo / relative).is_file():
                        source_files.add(relative)
                for item in value.values(): collect(item)
            elif isinstance(value, list):
                for item in value: collect(item)
        for definition in (repo / "Tools/assistant_knowledge").glob("*.json"):
            source_files.add(definition.relative_to(repo).as_posix())
            collect(json.loads(definition.read_text(encoding="utf-8")))
        for relative in source_files:
            dst=source/relative
            dst.parent.mkdir(parents=True,exist_ok=True)
            shutil.copy2(knowledge.relative_file(repo,relative),dst)
        assert not (source/".git").exists()
        assert knowledge.source_revision(source,database)=="unknown"
        identity=package_source_identity.write_identity(repo,source,database)
        revision=knowledge.git_value(repo,"rev-parse","HEAD")
        assert knowledge.source_revision(source,database)==revision
        qa={
          "What is Renegade?":"Windows-first game engine",
          "How do I make a river?":"LINK / UPDATE BED",
          "Can I add a waterfall?":"ADD WATERFALL"
        }
        for question,needle in qa.items():
            answer=bridge_server.knowledge_reply(question,source,database)
            assert needle.casefold() in answer.casefold(),(question,answer)
        catalogue = bridge_server.process_chat({"messages": [{"role":"user","content":"List the audited subsystems"}]},
                                               source, database, qwen_port=1)
        with closing(sqlite3.connect(index)) as db:
            rows = list(db.execute("SELECT id,feature FROM audited_features"))
            groups = db.execute("SELECT COUNT(DISTINCT subsystem) FROM audited_features").fetchone()[0]
        assert f"{len(rows)} features in {groups} subsystems" in catalogue["answer"]
        for fid, title in rows:
            assert title in knowledge.catalogue_reply(fid, source, database)
        assert "Vehicle Setup Wizard" in knowledge.catalogue_reply("Which features are in Vehicles?", source, database)
        import workflow_answers
        registry=source/"Tools/assistant_knowledge/workflows.json"
        for question,needle in {
            "How do I paint grass on terrain?":"Meadow - Open",
            "How do I add a minimap to my HUD?":"Navigation settings",
            "How do I change footsteps for a metal floor?":"10 Metal",
            "How do I add a meteor strike to my level?":"Strike On Start",
            "How do I place a stock vehicle?":"Vehicle Prefab",
            "How do I rig a custom vehicle?":"Vehicle Setup Wizard",
            "How do I resume a saved campaign?":"Load/Save",
            "How do I add an inventory screen?":"STARTER //",
            "How do I open Pinball?":"Editable Examples",
            "How do I add a castle module?":"Environment Model",
            "How do I add the stock pistol?":"Add stock weapon to project",
            "How do I place a rifle pickup on the map?":"Collect on touch",
            "How do I add the SG553 rifle soldier?":"SG553 Rifle Soldier",
            "How do I fit a rifle to an NPC?":"Add Weapon from Library",
            "How do I create a chest loot table?":"Apply loot table",
            "How do I create a proximity pickup?":"Proximity Pickup",
            "How do I import an OBJ model?":"CHOOSE / REPLACE MAP",
            "How do I save a projectile and assign it to my player?":"APPLY TO THIS PLAYER",
        }.items():
            answer=workflow_answers.verified_workflow(question,source,database,registry)
            assert answer and needle in answer,(question,answer)
            reply = bridge_server.process_chat({"messages": [{"role": "user", "content": question}]},
                                               source, database, qwen_port=1, qwen_timeout=0.1)
            assert reply["route"] == "local_verified_knowledge" and needle in reply["answer"], (question, reply)
        for question in ("Where can I find the Inspector in Studio?", "Where is the Studio Inspector?",
                         "Can I enable path tracing in the editor?", "How do I create a navigation grid for an NPC?",
                         "Where can I change the player's key bindings?", "Does Renegade expose every Wicked Editor tool?",
                         "Where do I add objects to the level in Studio?"):
            reply = bridge_server.process_chat({"messages": [{"role":"user", "content":question}]},
                                               source, database, qwen_port=1)
            assert reply["route"] == "local_verified_knowledge", (question, reply)
            unrelated = ("editable spline rivers", "SAVE AS NEW", "Windows-first game engine",
                         "MAKE CHARACTER", "CommandService exposes")
            assert not any(text in reply["answer"] for text in unrelated), (question, reply)
        # Editing an input after indexing must invalidate the corresponding answer.
        original_registry = registry.read_bytes()
        registry.write_bytes(original_registry + b" ")
        assert workflow_answers.verified_workflow("How do I rig a custom vehicle?", source, database) is None
        registry.write_bytes(original_registry)
        matrix = source / "docs/FEATURE_MATRIX.csv"
        original_matrix = matrix.read_bytes()
        matrix.write_bytes(original_matrix + b" ")
        assert "has changed" in knowledge.catalogue_reply("List the subsystems", source, database)
        matrix.write_bytes(original_matrix)
        changed=source/"Studio/src/PlayerProjectileEditor.cpp"
        with changed.open("a",encoding="utf-8") as f: f.write("\n// source changed after packaging\n")
        assert workflow_answers.verified_workflow(
            "How do I save a projectile and assign it to my player?",source,database,registry) is None
        # Fail closed if the package database no longer matches its identity.
        manifest=json.loads(identity.read_text(encoding="utf-8"))
        manifest["database_sha256"]="0"*64
        identity.write_text(json.dumps(manifest),encoding="utf-8")
        assert knowledge.source_revision(source,database)=="unknown"
        rejected=bridge_server.knowledge_reply("What is Renegade?",source,database)
        assert "different revision" in rejected,(rejected)
        # Restoring the manifest does not bypass per-fact source file hashes.
        manifest["database_sha256"]=knowledge.sha(database)
        identity.write_text(json.dumps(manifest),encoding="utf-8")
        target=source/"README.md"
        with target.open("a",encoding="utf-8") as f:
            f.write("\nQA source-hash mismatch\n")
        untrusted=knowledge.search(database,"What is Renegade?",source,strict=True)
        assert not any(x["id"]=="renegade-identity" for x in untrusted["verified_facts"])
        print("PASS: Gitless package identity, three routed answers, existing Gitless workflows, stale index and changed source rejection")


if __name__=="__main__":
    main()
