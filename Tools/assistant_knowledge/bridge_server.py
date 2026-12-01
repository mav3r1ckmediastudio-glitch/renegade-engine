"""RA-01 / RA-02 local knowledge-first bridge.

Runs as a separate opt-in loopback-only service. No editor privileges,
filesystem writing, cloud connection or model weights. Calls only the
bundled Qwen on loopback to select documentation evidence when configured.

Start:
  C:\\Python314\\python.exe Tools/assistant_knowledge/bridge_server.py
Native Studio experimental assistant connects to 127.0.0.1:8384/chat.
"""
from __future__ import annotations

import argparse
import json
import re
import sqlite3
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from pathlib import Path
from urllib.error import HTTPError, URLError
from urllib.request import Request, urlopen

try:
    from . import knowledge, workflow_answers, dialogue_guidance
except ImportError:
    import knowledge
    import workflow_answers
    import dialogue_guidance

HERE = Path(__file__).resolve().parent
ENGINE_TERMS = frozenset({
    "renegade", "wicked", "studio", "editor", "inspector", "projectile",
    "projectiles", "hitscan", "arrow", "arrows", "bullet", "bullets", "bolt", "bolts", "spawn", "bow", "weapon",
    "glass", "impact", "impacts", "decals", "decal", "damage", "sfx", "fx",
    "nintendo", "playstation", "xbox", "deployment", "bootstrap", "diagnostics", "logfile", "packaged", "reimport", "export", "devkit", "weapon", "weapons", "equipment", "loadout", "loadouts", "surface", "surfaces", "retarget", "script",
    "npc", "scene", "scenes", "asset", "assets", "launch", "player",
    "model", "import", "importer", "obj", "terrain", "river", "rivers", "riverbed", "riverbeds",
    "waterfall", "waterfalls", "tributary", "tributaries", "animation",
    "character", "characters", "npcs", "scripts", "action", "actions", "lua",
    "widget","widgets","backdrop","layout","gizmo","prefab","prefabs","shader","viewport","renderer",
    "collider","colliders","colliding","collision","footstep","footsteps","underfoot","simulation",
    "handgun","firearm","pistol","mesh","meshes","filename","relink","mp4","vsync",
    "patrol", "wander", "wandering", "socket", "sockets", "psp", "timing", "gravity",
})
CAPABILITY_TERMS = frozenset({"engine", "world", "game", "level"})
CAPABILITY_VERBS = frozenset({"create", "build", "generate", "automatically",
                               "autonomous", "make", "implement", "supports"})
MAX_REQUEST_BYTES = 32 * 1024
MAX_ANSWER_LENGTH = 1100


def is_renegade_question(question: str) -> bool:
    tokens = set(re.findall(r"[a-z0-9_]+", question.lower()))
    import_request=bool(re.search(
        r"\b(?:import|load|bring in)\b.{0,55}\b(?:mesh|glb|fbx|obj|3d object)s?\b",
        question,re.IGNORECASE))
    stock_request=bool(re.search(
        r"\b(?:set up|setup|make|create|add|attach|wire|connect|trigger)\b.{0,50}\b(?:sliding door|interactive door|door action|switch|trigger zone|pickup|relay|sound action|play sound action)\b",
        question,re.IGNORECASE))
    return bool(knowledge.creator_help.DOCUMENT_QUERY.match(question.strip()) or "engine" in tokens or stock_request or import_request or knowledge.CATALOGUE_REQUEST.search(question) or workflow_answers.is_workflow_question(question) or tokens & ENGINE_TERMS or
                (tokens & CAPABILITY_TERMS and tokens & CAPABILITY_VERBS))


def last_user_question(body: dict) -> str:
    messages = body.get("messages", [])
    if not isinstance(messages, list) or len(messages) > 32:
        raise ValueError("Expected a bounded messages list")
    for message in reversed(messages):
        if (isinstance(message, dict) and message.get("role") == "user" and
                isinstance(message.get("content"), str)):
            question = message["content"].strip()
            if not question or len(question) > 1200:
                raise ValueError("Invalid question length")
            return question
    raise ValueError("No user question")


def knowledge_reply(question: str, repo: Path, database: Path, model_port=None, *, context=None, topics=None, focused=None) -> str:
    """Prefer checked workflows and current creator guides. Label historical document searches."""
    try:
        result = knowledge.search(database, question, repo, limit=3, strict=True)
    except (OSError, ValueError, KeyError, sqlite3.Error):
        return ("I can't verify Renegade's documentation index right now. "
                "Try again after the local knowledge database is rebuilt.")
    if result.get("checkout_changed_since_index"):
        return ("Renegade's knowledge index was built against a different "
                "revision. Rebuild it before relying on feature instructions.")
    reference = knowledge.creator_help.reference_answer(question, repo, database)
    if reference:
        return reference
    catalogue = knowledge.catalogue_reply(question, repo, database)
    if catalogue:
        return catalogue
    if re.search(r"\b(?:android|apk|playstation|nintendo|switch (?:hardware|deployment|console|devkit)|xbox|app store|steam workshop)\b", question, re.I) and re.search(
            r"\b(?:build|export|deploy\w*|publish\w*|uploads?|sign|wizard)\b", question, re.I):
        return "I have no verified export or publishing procedure for that target in this build."
    script = knowledge.creator_help.named_script(question, repo, database)
    if script:
        return script
    recipe = workflow_answers.verified_workflow(question, repo, database)
    if not recipe and workflow_answers.is_workflow_question(question, applicable_only=True):
        return "The saved guide for that workflow could not be verified against this build. Rebuild its knowledge index before relying on the steps."
    if recipe and not context:
        # Saving the projectile and applying it are consecutive steps of one
        # verified workflow. A model search for two subjects loses the apply step.
        if re.fullmatch(
            r"(?:how (?:do|can|should) (?:i|we) |how to )?(?:save|create) "
            r"(?:(?:a|an|my|the|new|custom) )*(?:projectile|arrow|bullet|bolt) "
            r"and (?:then )?(?:assign|apply|equip|attach|bind) it (?:to|on) "
            r"(?:(?:the|my|a) )?(?:player(?:'s weapon)?|weapon|bow)[?.! ]*",
            question, re.I,
        ):
            return recipe
        heading = recipe.partition("\n")[0]
        label = heading.removeprefix("Here's how to ").removesuffix(" in Renegade Studio:")
        outside = re.sub(re.escape(label), "", question, flags=re.I)
        if outside != question and not re.search(r"\b(?:and|also|as well as|while|plus|versus)\b",outside,re.I):
            return recipe
    if focused is None:
        focused = knowledge.creator_help.focused_guides(repo, database, question, context)
    if focused:
        return knowledge.creator_help.format_entries(focused)
    # Each wizard belongs to a particular workspace. A generic word like
    # "screen" must not redirect an explicit equipment request to UI Designer.
    wizard = knowledge.creator_help.requested_wizard(question,repo,database)
    if wizard and not re.search(r"\b(?:also|as well as|another task)\b",question,re.I):
        return knowledge.creator_help.format_entries([wizard])
    # Keep routing prompts small while retaining whole prior replies for local provenance matching.
    request = knowledge.creator_help.search_request(context, question)
    multipart = bool(re.search(r"\b(?:and|plus|also|both|as well as|while|instead of|differ\w*|versus)\b", question, re.I))
    if model_port and (context or multipart):
        if topics is None:
            topics = knowledge.creator_help.select_topics(repo, database, request, model_port)
        if context or len(topics) > 1:
            combined = knowledge.creator_help.answer(repo, database, question, model_port, topics=topics, context=context)
            if combined:
                return combined
            if context:
                return "Which object or control do you mean? I could not verify an answer to that follow-up."
    # HOW-TO requests take a QA-backed ordered workflow before isolated facts.
    # Returned controls and citations come from local evidence.
    if recipe:
        return recipe
    how_to = bool(re.search(r"\b(?:how|steps|show me)\b",question,re.IGNORECASE))
    river_topic = bool(re.search(r"\b(?:river|rivers|riverbed|riverbeds|waterfall|waterfalls|tributary|tributaries)\b",
                                 question,re.IGNORECASE))
    facts = result["verified_facts"]
    if not (river_topic and facts) and (model_port or how_to or not facts):
        response = knowledge.creator_help.answer(repo, database, question, model_port, topics=topics)
        if response:
            return response
    if how_to and not (river_topic and facts):
        return ("I do not have verified step-by-step instructions for that specific task. "
                "Tell me the editor panel and what you want to change; I will not "
                "substitute unrelated facts or invent controls.")
    if not facts:
        return ("I don't have a verified Renegade answer for that yet. "
                "I won't guess at editor features. The knowledge database "
                "can be expanded from the current source and tested workflow.")
    # FTS may return several source-verified river facts sharing generic tags.
    # Match the creator's requested task before choosing which verified answer
    # to present, rather than blending creation, troubleshooting and waterfalls.
    if river_topic:
        requested_id = None
        if re.search(r"\bwaterfalls?\b", question, re.IGNORECASE):
            requested_id = "waterfall-current-controls"
        elif re.search(r"\b(gap|gaps|fit|fitting|bank|banks|riverbed|riverbeds|link|linked)\b",
                       question, re.IGNORECASE):
            requested_id = "river-v2-terrain-width"
        elif re.search(r"\b(draw|drawing|create|make|build)\b", question, re.IGNORECASE):
            requested_id = "river-v2-draw-and-link"
        elif re.search(r"\b(adjust|controls|settings|speed|foam|flow|width|node|nodes)\b",
                       question, re.IGNORECASE):
            requested_id = "river-v2-current-controls"
        if requested_id:
            scoped = [fact for fact in facts if fact["id"] == requested_id]
            if scoped:
                facts = scoped
    parts = []
    budget = MAX_ANSWER_LENGTH
    if how_to and river_topic:
        parts.append("These are source-verified controls; I cannot inspect or change your open level.\n")
    for fact in facts:
        source = fact["sources"][0] if fact.get("sources") else ""
        paragraph = fact["answer"].strip()
        citation = f" [Source: {source}]" if source else ""
        entry = paragraph + citation
        if parts and len("\n\n".join(parts)) + len(entry) + 2 > budget:
            break
        parts.append(entry[:budget])
    return "\n\n".join(parts)[:MAX_ANSWER_LENGTH]


def process_chat(body: dict, repo: Path, database: Path,
                 qwen_port: int = 8383, qwen_timeout: int = 45, model_port=None) -> dict:
    question = last_user_question(body)
    messages = body.get("messages", [])
    previous = next((m["content"] for m in reversed(messages[:-1]) if isinstance(m,dict) and
                     m.get("role")=="user" and isinstance(m.get("content"),str) and
                     not dialogue_guidance.is_followup(m["content"])), "")
    follow = bool(re.fullmatch(r"(?:where (?:do i|should i) click(?: next)?|where is (?:that|it)|how do i open (?:that|it)|what about .{2,65})[?.! ]*",question,re.I))
    if not model_port and follow and previous and not dialogue_guidance.is_followup(question):
        if is_renegade_question(previous) or knowledge.creator_help.candidates(repo,database,previous):
            question = previous[:650] + " " + question
    bounded = (dialogue_guidance.scope_reply(question) or
               dialogue_guidance.clarification(question,repo,database) or
               dialogue_guidance.followup_reply(question,body.get("messages",[]),repo,database))
    if previous and dialogue_guidance.is_followup(question) and (not bounded or bounded.startswith("I cannot verify a preceding")):
        if knowledge.creator_help.candidates(repo,database,previous):
            bounded = knowledge_reply(previous + " " + question, repo, database, model_port)
    if bounded:
        return {"answer": bounded, "route": "local_verified_knowledge", "editor_access": False}
    context = None
    changed_subject = re.search(r"\b(?:new subject|separate question|unrelated question|switch(?:ing)? topics?|different subject)\b",question,re.I)
    if model_port and previous and not changed_subject:
        # A model-assisted lookup can recognise a paraphrase that the lexical
        # route misses. Recover the checked entry served on that turn as well.
        turns = [dict(role=m["role"], content=m["content"][:3000]) for m in messages[:-1]
                 if isinstance(m,dict) and m.get("role") in ("assistant","user") and isinstance(m.get("content"),str)]
        previous_exchange = {"preceding": turns[-4:], "latest_question": question}
        if (is_renegade_question(previous) or knowledge.creator_help.candidates(repo,database,previous)
                or knowledge.creator_help.previous_entries(repo,database,previous_exchange)):
            context = previous_exchange
    domain = is_renegade_question(question) or bool(knowledge.creator_help.candidates(repo, database, question))
    topics = None
    focused = None
    if model_port and not domain:
        focused = knowledge.creator_help.focused_guides(repo, database, question, context)
    if model_port and not domain and not focused:
        topics = knowledge.creator_help.select_topics(repo, database, knowledge.creator_help.search_request(context, question), model_port)
    if domain or focused or topics or (context and knowledge.creator_help.adjacent_control(question,
            knowledge.creator_help.previous_entries(repo,database,context))):
        return {"answer": knowledge_reply(question, repo, database, model_port, context=context, topics=topics, focused=focused),
                "route": "local_verified_knowledge", "editor_access": False}
    if model_port:
        # A creator can describe the desired effect without naming the tool.
        # Only enter this fallback after ordinary verified lookup found no match.
        ranked = knowledge.creator_help.ranked_guides(repo, database, question)
        authoring = re.search(r"\b(?:add|assign|configure|edit|place|preview|render|bind|equip|attach|import|export|source type)\b",question,re.I)
        if authoring and ranked and ranked[0][0]>=6 and (len(ranked)==1 or ranked[0][0]>1.3*ranked[1][0]):
            reply = knowledge_reply(question, repo, database, model_port, topics=[ranked[0][1]])
            return {"answer":reply, "route":"local_verified_knowledge", "editor_access":False}
        expanded = knowledge.creator_help.expand_query(question, model_port)
        if expanded or (authoring and ranked):
            return {"answer":"Which tool or object are you working with? I could not verify instructions for that in the local guides.",
                    "route":"local_verified_knowledge", "editor_access":False}
    if body.get("lookup_only") is True:
        return {"answer": "", "route": "no_engine_match", "editor_access": False}
    # Ordinary chat retains existing Qwen behaviour. This bridge must never
    # inject tool calls, execute editor commands or change project files.
    original = json.dumps(body, ensure_ascii=False).encode("utf-8")
    request = Request(f"http://127.0.0.1:{qwen_port}/chat", data=original,
                      headers={"Content-Type": "application/json"},
                      method="POST")
    try:
        with urlopen(request, timeout=qwen_timeout) as response:
            if response.status != 200:
                raise RuntimeError("Local conversation model returned an HTTP error")
            raw = response.read(128 * 1024 + 1)
            if len(raw) > 128 * 1024:
                raise ValueError("Local conversation response too large")
            result = json.loads(raw)
        if not isinstance(result, dict) or not isinstance(result.get("answer"), str):
            raise ValueError("Local conversation model returned no answer")
        return {"answer": result["answer"][:MAX_ANSWER_LENGTH],
                "route": "local_qwen_conversation", "editor_access": False}
    except (OSError, ValueError, RuntimeError, HTTPError, URLError):
        return {"answer": ("The optional local conversation model is unavailable. "
                           "Verified Renegade knowledge questions still work."),
                "route": "qwen_unavailable", "editor_access": False}


def handler_factory(repo: Path, database: Path, qwen_port: int, model_port=None):
    class KnowledgeBridgeHandler(BaseHTTPRequestHandler):
        server_version = "RenegadeLocalKnowledgeBridge/0.1"

        def log_message(self, format, *args):
            # No chat/question content is written to logs.
            pass

        def do_GET(self):
            if self.path != "/health":
                self.send_error(404)
                return
            payload = {"ok": database.is_file(), "read_only": True,
                       "model_weights_added": False}
            self._respond(200 if payload["ok"] else 503, payload)

        def do_POST(self):
            if self.path != "/chat":
                self.send_error(404)
                return
            try:
                length = int(self.headers.get("Content-Length", "0"))
                if not 0 < length <= MAX_REQUEST_BYTES:
                    self._respond(413, {"error": "Invalid request size"})
                    return
                data = json.loads(self.rfile.read(length))
                if not isinstance(data, dict):
                    raise ValueError("Expected JSON object")
                reply = process_chat(data, repo, database, qwen_port=qwen_port, model_port=model_port)
                self._respond(200, reply)
            except (ValueError, TypeError, UnicodeError):
                self._respond(400, {"error": "Invalid local chat request"})

        def _respond(self, status: int, data: dict):
            raw = json.dumps(data, ensure_ascii=False).encode("utf-8")
            self.send_response(status)
            self.send_header("Content-Type", "application/json; charset=utf-8")
            self.send_header("Cache-Control", "no-store")
            self.send_header("Content-Length", str(len(raw)))
            self.end_headers()
            self.wfile.write(raw)

    return KnowledgeBridgeHandler


def main():
    parser = argparse.ArgumentParser(description="Read-only localhost Renegade assistant bridge")
    parser.add_argument("--repo", type=Path, default=knowledge.DEFAULT_REPO)
    parser.add_argument("--db", type=Path, default=None)
    parser.add_argument("--port", type=int, default=18384)
    parser.add_argument("--qwen-port", type=int, default=8383)
    parser.add_argument("--evidence-model-port", type=int, help="Optional bundled llama.cpp evidence selector")
    args = parser.parse_args()
    if args.port == args.qwen_port:
        parser.error("Bridge and Qwen ports must differ")
    repo = args.repo.resolve()
    db = (args.db or repo / "BUILD/assistant_knowledge.sqlite").resolve()
    if not db.is_file():
        parser.error("No database; run knowledge.py build first")
    server = ThreadingHTTPServer(("127.0.0.1", args.port),
                                 handler_factory(repo, db, args.qwen_port, args.evidence_model_port))
    print(f"Renegade read-only bridge active on 127.0.0.1:{args.port}; "
          f"Qwen fallback is 127.0.0.1:{args.qwen_port}", flush=True)
    try:
        server.serve_forever(poll_interval=0.25)
    except KeyboardInterrupt:
        pass
    finally:
        server.server_close()


if __name__ == "__main__":
    main()
