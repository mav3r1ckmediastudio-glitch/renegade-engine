"""Offline guide retrieval through the same bridge shipped with the companion."""
import json
import os
import sqlite3
import sys
import unittest
from pathlib import Path
from unittest.mock import patch

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "Tools/assistant_knowledge"))
import bridge_server
import creator_help

DB = Path(os.environ.get("RENEGADE_KNOWLEDGE_TEST_DB", ROOT / "BUILD/assistant_knowledge.sqlite"))


def chat(*questions):
    return bridge_server.process_chat(
        {"messages": [{"role": "user", "content": q} for q in questions], "lookup_only": True},
        ROOT, DB, qwen_port=1,
    )


class CreatorHelpTests(unittest.TestCase):
    def test_full_feature_register_has_usable_answers(self):
        with sqlite3.connect(DB) as db:
            expected = set(db.execute("SELECT id FROM audited_features"))
            actual = set(db.execute("SELECT key FROM creator_entries WHERE kind='guide'"))
            self.assertEqual(actual, expected)
        folder = Path(__file__).parent
        questions = json.loads((folder / "readiness_questions.json").read_text())
        checks = json.loads((folder / "readiness_answer_terms.json").read_text())
        self.assertEqual(set(checks), set(questions))
        for feature, question in questions.items():
            with self.subTest(feature=feature):
                response = chat(question)
                self.assertEqual(response["route"], "local_verified_knowledge")
                answer = response["answer"].lower()
                self.assertIn("[source:", answer)
                self.assertTrue(any(term.lower() in answer.split("[source:")[0] for term in checks[feature]), answer)

    def test_save_and_assign_projectile_with_evidence_model_enabled(self):
        question = "How do I save a projectile and assign it to the player?"
        with patch.object(creator_help, "select_topics", side_effect=AssertionError("Unexpected model routing")):
            reply = bridge_server.process_chat(
                {"messages": [{"role": "user", "content": question}]}, ROOT, DB, model_port=1)
        for step in ("SAVE AS NEW", "APPLY TO THIS PLAYER", "[Source:"):
            self.assertIn(step, reply["answer"])

    def test_player_setup_and_followup(self):
        q = "how do i setup a weapon for the player?"
        for response in (chat(q), chat(q,"Where do I click?")):
            self.assertIn("Back to Studio",response["answer"])
            self.assertIn("Add > Weapon Editor",response["answer"])

    def test_player_state_and_npc_equipment_have_distinct_owners(self):
        self.assertIn("carry over", chat("What do I choose to keep my item when I move to another level?")["answer"])
        self.assertIn("Open Weapon Setup", chat("How do I give a guard a gun?")["answer"])

    def test_stock_script_uses_real_property_labels(self):
        answer = chat("What properties does the Rising Garage Door script expose?")["answer"]
        for term in ("Height","Beam Start","Beam End","GarageDoor.lua"):
            self.assertIn(term,answer)

    def test_project_and_scene_file_owners(self):
        project = chat("Which file do I reopen in the project hub?")["answer"]
        self.assertIn(".renegade", project)
        self.assertNotIn(".wiscene", project)
        self.assertIn(".wiscene", chat("How do I reopen the saved scene?")["answer"])

    def test_fitting_the_enemy_does_not_add_the_player_arms_tour(self):
        reply = chat("How do I attach a library rifle to a guard and preview his firing pose?")["answer"]
        self.assertIn("Open Weapon Setup", reply)
        self.assertNotIn("Back to Studio", reply)

    def test_compound_queries_keep_both_owners(self):
        result = creator_help.focused_guides(ROOT, DB,
            "I want a rifle in my initial loadout and a second rifle as a pickup on the floor.")
        self.assertEqual({r.key for r in result}, {"REN-EQP-001", "REN-LOOT-002/collect-on-touch"})
        result = creator_help.focused_guides(ROOT, DB,
            "Which file should I open in my project and how do I mix ambient sounds?")
        self.assertFalse(result)

    def test_editor_shortcuts_and_loot_rolls(self):
        bindings = chat("Are editor shortcuts also gameplay bindings for the player?")["answer"]
        self.assertIn("GameplayInput.renegade-input", bindings)
        self.assertIn("viewport shortcuts", bindings)
        empty = chat("My loot crate was empty. Can it roll twice?")["answer"]
        self.assertIn("rolls nothing", empty)
        self.assertIn("second time", empty)

    def test_implicit_engine_question_uses_checked_focus_before_model_fallback(self):
        with patch.object(bridge_server, "is_renegade_question", return_value=False), \
             patch.object(creator_help, "candidates", return_value=[]), \
             patch.object(creator_help, "select_topics", return_value=[]):
            result = bridge_server.process_chat({"messages":[{"role":"user","content":
                "Does a boulder use a collision box or a capsule?"}],"lookup_only":True},ROOT,DB,model_port=1)
        self.assertIn("rock box", result["answer"])
        self.assertIn("[Source:",result["answer"])

    def test_guide_navigation_inherits_only_the_matching_workspace(self):
        message = {"role":"user","content":"Where is help in the screen designer?"}
        rows = creator_help.focused_guides(ROOT, DB, "How do I return to the previous step in that tour?",
                                         {"preceding":[message]})
        self.assertEqual([r.key for r in rows], ["REN-UI-GUIDANCE-001"])
        self.assertFalse(creator_help.focused_guides(ROOT, DB, "What size are the rotor blades?",
                                                     {"preceding":[message]}))

    def test_named_script_parameters_and_events(self):
        values = chat("Which defaults are declared on the Ammo Pickup script?")["answer"]
        self.assertIn("Rounds defaults to 10", values)
        self.assertIn("AmmoPickup.lua", values)
        zone = chat("Which events does the Win Zone script use?")["answer"]
        self.assertIn("zone.win.enter", zone)
        self.assertIn("zone.complete", zone)

    def test_semantic_topic_labels_cannot_supply_answer_text(self):
        for value in ([False], [-1], [100000], ["invented control"]):
            with self.subTest(value=value), patch.object(creator_help, "model_json", return_value=value):
                self.assertEqual(creator_help.select_topics(ROOT, DB, "where do I begin?", 1), [])

    def test_agreement_survives_empty_second_selection(self):
        question = "How do I restore the visible viewport grid?"
        with patch.object(creator_help, "model_json", return_value=["viewport grid"]):
            topics = creator_help.select_topics(ROOT, DB, question, 1)
        self.assertEqual([e.key for e in topics], ["REN-REN-004"])
        with patch.object(creator_help, "choose_evidence", return_value=[]):
            result = creator_help.answer(ROOT, DB, question, 1, topics=topics)
        self.assertIn("press G", result)
        self.assertIn("[Source:", result)

    def test_previous_reply_is_only_a_pointer_into_verified_evidence(self):
        question = "What button was beside it again?"
        row = next(row for row in creator_help.directory(ROOT, DB, ("guide",)) if row["key"]=="REN-WPN-WIZ-001")
        context = {"preceding":[{"role":"assistant","content":row["answer"]}], "latest_question":question}
        previous = creator_help.previous_entries(ROOT,DB,context)
        self.assertIn("Back to Studio", creator_help.adjacent_control(question, previous))
        context["preceding"][0]["content"] = "Click a fictional button beside a fictional menu."
        self.assertFalse(creator_help.previous_entries(ROOT,DB,context))

    def test_semantic_only_previous_question_keeps_its_verified_subject(self):
        entry = next(r for r in creator_help.directory(ROOT, DB, ("guide",)) if r["key"]=="REN-WPN-WIZ-001")
        turns = [{"role":"user", "content":"Where do I begin with fitting these together?"},
                 {"role":"assistant", "content":entry["answer"]},
                 {"role":"user", "content":"What was the neighbouring button called again?"}]
        with patch.object(bridge_server, "is_renegade_question", return_value=False), \
             patch.object(creator_help, "candidates", return_value=[]), \
             patch.object(creator_help, "select_topics", return_value=[]):
            reply = bridge_server.process_chat({"messages":turns,"lookup_only":True},ROOT,DB,model_port=1)
        self.assertIn("Wizard beside Back to Studio", reply["answer"])

    def test_documented_night_sky_fact_survives_an_empty_model_selection(self):
        with patch.object(creator_help, "choose_evidence", return_value=[]):
            result = creator_help.answer(ROOT, DB, "Why check the time of day before tuning stars?", 1, topics=[])
        self.assertIn("night-time sun position", result)
        self.assertIn("[Source:", result)

    def test_script_vector_and_leading_dot_defaults(self):
        answer = chat("Which defaults does the Meteor Strike library script declare?")["answer"]
        self.assertIn("Approach Offset defaults to {x=-32, y=48, z=8}", answer)
        self.assertIn("Shake Strength defaults to .25", answer)

    def test_rendering_a_whole_scene_is_not_an_autonomous_request(self):
        self.assertIsNone(bridge_server.dialogue_guidance.scope_reply(
            "Can I show an editor grid without switching the whole scene to wireframe?"))

    def test_unnamed_authoring_tool_cannot_fall_through_to_character_chat(self):
        question = "A bell should sound as if it is at the tower, not everywhere. What source type do I add?"
        with patch.object(creator_help, "select_topics", return_value=[]), \
             patch.object(creator_help, "choose_evidence", return_value=[]), \
             patch.object(creator_help, "expand_query", return_value=""):
            result = bridge_server.process_chat({"messages":[{"role":"user","content":question}],
                "lookup_only":True}, ROOT, DB, model_port=1)
            self.assertIn("Add 3D Sound",result["answer"])
            self.assertIn("[Source:",result["answer"])
            social = bridge_server.process_chat({"messages":[{"role":"user","content":"Can I order a pizza?"}],
                "lookup_only":True}, ROOT, DB, model_port=1)
            self.assertEqual(social["route"], "no_engine_match")

    def test_generic_screen_language_does_not_change_wizard_owner(self):
        for question,control in [
            ("How do I get the guided setup for my player gun on screen?", "Wizard beside Back to Studio"),
            ("Where is the wizard for fitting an NPC rifle?", "Open Weapon Setup"),
            ("Which wizard sets up the chassis on my van?", "Vehicle Setup Wizard"),
        ]:
            with self.subTest(question=question):
                result=chat(question)["answer"]
                self.assertIn(control,result)
                self.assertNotIn("Wizard beside Search",result)

    def test_off_topic_and_unshipped_targets(self):
        self.assertEqual(chat("Can I order a pizza?")["route"],"no_engine_match")
        self.assertNotIn("[Source:",chat("Can the engine deploy to PlayStation 8?")["answer"])

    def test_invalid_model_selection_cannot_create_controls_or_citations(self):
        entries = [creator_help.Entry("one","guide","a","Known text",["guide.md"],True)]
        for value in (["invented answer"],[0],[1,999],{"id":1},[True]):
            with self.subTest(value=value), patch.object(creator_help,"model_json",return_value=value):
                self.assertIsNone(creator_help.choose_evidence("question",entries,1,1))
        with patch.object(creator_help,"model_json",return_value=[1]):
            self.assertEqual(creator_help.choose_evidence("question",entries,1,1),entries)

    def test_reference_search_is_labelled(self):
        answer=chat("Search the local docs for vegetation presets")["answer"]
        self.assertIn("reference excerpts",answer)
        self.assertIn("[Source:",answer)
