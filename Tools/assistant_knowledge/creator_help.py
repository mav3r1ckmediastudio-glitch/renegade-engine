"""Offline creator help compiled from authored topics, manual sections and stock Lua metadata."""
import hashlib
import math
from collections import Counter
from functools import lru_cache
import json
import re
import sqlite3
from contextlib import closing
import subprocess
from urllib.request import Request, urlopen
from typing import NamedTuple

# Only these creator-facing documents/sections are eligible for direct quotation.
# Historical PR receipts and proposals stay in the separate reference index.
SECTIONS = {
    "docs/PHASE3_EDITOR_USABILITY.md": {"Controls"},
    "docs/PHASE3_SUN_TIME_OF_DAY_AUTHORING.md": {"Creator workflow"},
    "docs/INVENTORY_G4B3C4_CREATOR_WORKFLOW.md": {"Creator workflow"},
    "docs/WEATHER_V2_GATE3_SCRIPTING_2026-10-29.md": {"Creator API", "Example"},
    "docs/PHASE5_GATE7_RAY_PATH_TRACING.md": {"REAL-TIME RAY TRACING", "PATH TRACE // REFERENCE PREVIEW"},
    "docs/LIGHT_PICKER_AND_BEHAVIOURS.md": {"Creator workflow"},
    "docs/PARTICLE_PICKER_AND_LAYERED_EFFECTS.md": {"Creator workflow", "Stationary animation", "Preview and controls", "Movement fields and natural variation", "Composite scene selection", "Lifetime controls"},
    "docs/SCENE_ASSEMBLY_WORKFLOW.md": {"Creator interaction", "Functional assembly workflow"},
    "docs/PHASE6_GATE3_SPATIAL_AUDIO.md": {"Sound Source", "Scene Mix"},
    "docs/BREAKABLE_OBJECTS_GUIDE.md": {"1. Model the pieces in Blender", "2. Set up the break in Renegade Studio", "3. Test and tune", "If the result looks wrong", "Break rules for weapons and physics", "Explosive props", "Debris timing"},
    "docs/UI_MINIMAP_AUTHORING.md": {"Marker setup", "Artwork and full map", "C++ and creator Lua"},
    "docs/UI_PLAYER_HURT_FEEDBACK.md": {"Custom appearance and editing", "Damage and lifecycle", "Governed Lua"},
    "docs/TERRAIN_PROP_P2.md": {"Creator workflow", "Placement rules"},
    "docs/DIALOGUE_EDITOR.md": {"Creator workflow", "In-game behaviour"},
    "docs/DIALOGUE_SCRIPTING.md": {"Copyable NPC example", "Events and assets"},
    "docs/DIALOGUE_DISPLAYS.md": {"Creator workflow", "Dialogue element roles"},
    "Examples/Vehicles/VEHICLE_TEMPLATE_LIBRARY.md": {"Vehicle setup wizard", "Cockpit camera", "Tracked vehicle tuning", "Helicopter and spacecraft rigs"},
    "docs/CREATOR_GUIDE.md": {"Open a project and save your work", "Select, transform and make assemblies", "Terrain, rivers and waterfalls", "Environment and weather", "Lights", "Layered particle effects", "Scripts and reuse", "Test and build a game"},
    "docs/manual/MODEL_IMPORTER.md": "*",
    "docs/NPC_WEAPON_LOOT_AND_GIBS.md": {"In Studio", "Guided weapon setup", "Placing a weapon pickup", "Authoring loot", "Optional death fragments", "In game", "Scripting"},
    "docs/SCREEN_CAROUSEL.md": {"Screen carousel"},
    "docs/SCREEN_LIQUID_FILL_AUTHORING.md": {"Inspect the supplied vial", "Build a different gauge", "Preview, save and reuse"},
    "docs/UI_LOCATION_ZONE_AUTHORING.md": {"Author a location", "Font picker in the Location Zone Inspector"},
    "docs/UI_WORLD_NAVIGATION_AUTHORING.md": {"Add and customise a bar", "Appearance presets and portable prefabs"},
    "docs/MEADOW_GRASS_PRESETS.md": {"Stock vegetation presets"},
    "docs/TERRAIN_PROP_P3.md": {"Creator workflow"},
    "docs/UI_DESIGNER_GUIDANCE_RELEASE_REQUIREMENTS.md": {"Try a minimap or animated bottle"},
    "docs/SCREEN_MANUAL_GEOMETRY.md": {"Behaviour and ownership"},
    "docs/PARTICLE_LUA_API.md": {"Particle effects from Lua", "Calls"},
    "docs/PARTICLE_SHAPES_TIMING.md": {"Particle shapes and effect timing"},
    "docs/PARTICLE_LIFETIME_CONTROLS.md": {"Particle lifetime controls", "Lua"},
    "docs/UI_AMMO_COUNTER.md": {"Equipped-weapon ammo counter", "Bindings and scripting"},
    "docs/FOOTSTEPS.md": {"Project audio"},
}
STOP = set("""a an the i im id my me you your we our someone how what where when why which who without looks look someone something really simply like back away cannot still
can could would should do does did have has had will is isnt were is this that these those as at
of on to for if or and on in into with from by be it its itll there then than like want need
please tell get there just some something way know actually use using used make making so
whats theres about available possible help enable set turn change choose add create
current engine renegade studio alpha game level""".split())
SYNONYMS = {"setup":"fit", "gun":"weapon", "firearm":"weapon", "guns":"weapon",
            "colours":"colour", "colors":"colour", "color":"colour", "keybind":"binding",
            "settings":"setting", "configure":"fit", "configuring":"fit", "armour":"armor",
            "characters":"character", "guard":"npc", "soldier":"npc", "enemies":"enemy", "mob":"npc", "enemy":"npc",
            "avatar":"player", "guided":"wizard", "wizardry":"wizard", "rerolling":"reroll", "jumping":"jump", "bindings":"binding", "textures":"texture", "shutter":"garage", "faster":"speed", "slower":"speed", "stalks":"trunk", "gunplay":"weapon", "shuffling":"shuffle", "firstperson":"fps",
            "grasses":"grass", "children":"child", "meshes":"mesh"}

def terms(text):
    text = re.sub(r"\b(?:another|next|different|between|across) (?:story flow )?levels?\b",
                  " leveltransition ", text, flags=re.I)
    text = re.sub(r"\bfirst[ -]person\b", "fps", text, flags=re.I)
    text = re.sub(r"\b(?:walk(?:ing)? (?:over|across)|run(?:ning)? over)\b", "touch", text, flags=re.I)
    tokens = []
    for word in re.findall(r"[a-z0-9_]+", text.lower()):
        if word in STOP or len(word) <= 1:
            continue
        word = SYNONYMS.get(word, word)
        if len(word) > 4 and word.endswith("s") and not word.endswith(("ss","us")):
            word = word[:-1]
        tokens.append(SYNONYMS.get(word, word))
    return list(dict.fromkeys(tokens))


def file_digest(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def insert(db, key, kind, title, aliases, answer, sources, digests):
    ids = db.execute("INSERT INTO creator_entries VALUES (NULL,?,?,?,?,?,?,?) RETURNING rowid",
                     (key, kind, title, json.dumps(aliases), answer, json.dumps(sources),
                      json.dumps([digests[p] for p in sources]))).fetchone()
    db.execute("INSERT INTO creator_search(rowid,topic,body) VALUES (?,?,?)",
               (ids[0], " ".join(terms(" ".join(aliases))), " ".join(terms(answer))))


def tracked_sources(repo, patterns):
    if (repo/".git").exists():
        listing = subprocess.check_output(["git", "-C", str(repo), "ls-files", "-z", "--", *patterns])
        return sorted(repo / entry.decode("utf-8") for entry in listing.split(b"\0") if entry)
    return sorted({path for pattern in patterns for path in repo.glob(pattern) if path.is_file()})


def index(repo, db, registry):
    if not registry.is_file():
        return {}
    db.executescript("""
        CREATE TABLE creator_entries(id INTEGER PRIMARY KEY, key TEXT UNIQUE, kind TEXT,
            title TEXT, aliases TEXT, answer TEXT, sources TEXT, hashes TEXT);
        CREATE TABLE creator_focus(entry_key TEXT PRIMARY KEY, facets TEXT NOT NULL);
        CREATE VIRTUAL TABLE creator_search USING fts5(topic,body,tokenize='porter unicode61');
    """)
    topics = json.loads(registry.read_text(encoding="utf-8-sig"))
    expected = {r[0] for r in db.execute("SELECT id FROM audited_features")}
    if {t["id"] for t in topics} != expected:
        raise ValueError("Creator topics and audited feature IDs differ")
    details = [dict(detail, id=topic["id"]+"/"+detail["id"])
               for topic in topics for detail in topic.get("details", [])]
    paths = {p for t in topics + details for p in t["sources"]} | set(SECTIONS)
    scripts = tracked_sources(repo, ["Library/Scripts/**/*.lua"])
    paths.update(p.relative_to(repo).as_posix() for p in scripts)
    digests = {p:file_digest(repo/p) for p in paths}
    db.execute("INSERT INTO metadata VALUES ('creator_registry_sha256',?)", (file_digest(registry),))
    for topic in topics:
        insert(db, topic["id"], "guide", topic["topics"][0], topic["topics"], topic["answer"], topic["sources"], digests)
    for detail in details:
        kind = detail.get("kind","detail")
        if kind not in {"control","detail"} or (kind=="control" and not detail.get("focus")):
            raise ValueError("Invalid creator detail type for " + detail["id"])
        insert(db, detail["id"], kind, detail["topics"][0], detail["topics"],
               detail["answer"], detail["sources"], digests)
    for topic in topics + details:
        if "focus" in topic:
            # Each rule requires every facet (e.g. owner, action and object).
            for rule in topic["focus"] + topic.get("followups", []):
                if len(rule) < 2 or any(not facet.strip() for facet in rule):
                    raise ValueError("Incomplete creator focus for " + topic["id"])
            facets = {"direct": topic["focus"], "followups": topic.get("followups", [])}
            db.execute("INSERT INTO creator_focus VALUES (?,?)", (topic["id"], json.dumps(facets)))
    for path, allowed in SECTIONS.items():
        title = ""
        parts = []
        seen = set()
        def flush():
            if not parts or not title or (allowed != "*" and title not in allowed):
                return
            # Keep paragraphs and fenced examples whole. Skip evidence/engineering prose.
            block = "\n".join(parts).strip()
            for i, para in enumerate(re.findall(r"\x60\x60\x60[\s\S]*?\x60\x60\x60|(?:(?!\n\s*\n|\x60\x60\x60)[\s\S])+", block)):
                para = para.strip()
                if len(para)<45 or len(para)>2400 or re.search(r"(?i)^\s*(?:>|implementation checkpoint|source adoption verifies|the registered|release verification|studio and standalone runtime each|to run the desktop)",para):
                    continue
                insert(db, f"{path}#{title}:{i}", "passage", title, [title], para, [path], digests)
        for line in (repo/path).read_text(encoding="utf-8-sig").splitlines():
            heading = re.match(r"^#{1,4} (.+)", line)
            if heading:
                flush()
                title, parts = heading[1], []
                seen.add(title)
            else:
                parts.append(line)
        flush()
        if allowed != "*" and allowed - seen:
            raise ValueError(f"{path}: missing creator sections {allowed - seen}")
    for script in scripts:
        content = script.read_text(encoding="utf-8-sig")
        region = re.search(r"renegade\.metadata\s*\(\s*\{([\s\S]*?)\}\s*\)", content)
        if not region:
            continue
        meta = region[1]
        header = meta.split("properties", 1)[0]
        def field(name):
            match = re.search(r'\b'+name+r'\s*=\s*"([^"]+)"', header)
            return match[1] if match else ""
        name, role, description = field("name"), field("role"), field("description")
        if not name or not role:
            continue
        labels = re.findall(r'\blabel\s*=\s*"([^"]+)"', meta)
        answer = f"{name} is a library {role}. {description} Select the intended object and assign the library {role} in the Inspector."
        if labels:
            answer += " Its exposed properties are " + ", ".join(labels) + "."
        defaults = []
        # Stock metadata is declarative Lua. Read literal scalar and vector
        # defaults, including leading-dot floats, without executing the script.
        number = r"[-+]?(?:\d+(?:\.\d*)?|\.\d+)(?:[eE][-+]?\d+)?"
        vector = r"\{\s*[xyz]\s*=\s*"+number+r"(?:\s*,\s*[xyz]\s*=\s*"+number+r"){2}\s*\}"
        literal = r'"(?:[^"\\]|\\.)*"|true|false|' + number + "|" + vector
        for prop in re.findall(r'\{(\s*name\s*=\s*"(?:[^"\\]|\\.)*"(?:[^{}"]|"(?:[^"\\]|\\.)*"|\{[^{}]*\})*)\}', meta):
            label = re.search(r'\blabel\s*=\s*"([^"]+)"', prop)
            value = re.search(r'\bdefault\s*=\s*('+literal+r')(?=\s*(?:,|$))', prop)
            if label and value:
                defaults.append(f"{label[1]} defaults to {value[1]}")
        if defaults:
            answer += "\nDefaults: " + "; ".join(defaults)
        listens = re.findall(r'\bevent\.name\s*==\s*"([^"]+)"', content)
        sends = re.findall(r'\bevents\.send\(\s*[^,\n]+,\s*"([^"]+)"', content)
        for verb, events in (("Listens for", listens), ("Sends", sends)):
            if events:
                answer += "\n" + verb + ": " + ", ".join(dict.fromkeys(events))
        path = script.relative_to(repo).as_posix()
        aliases = [name, re.sub(r"(?<=[a-z])(?=[A-Z])", " ", script.stem)]
        insert(db, path, "script", name, aliases, answer, [path], digests)
    return dict(db.execute("SELECT kind,count(*) FROM creator_entries GROUP BY kind"))


class Entry(NamedTuple):
    key: str
    kind: str
    title: str
    answer: str
    sources: list[str]
    explicit: bool


def indexed_revision(database):
    try:
        with closing(sqlite3.connect(database.resolve().as_uri()+"?mode=ro",uri=True)) as db:
            row = db.execute("SELECT value FROM metadata WHERE key='commit'").fetchone()
            return row[0] if row else None
    except sqlite3.Error:
        return None


def registry_current(repo, db):
    if not (repo/".git").exists():
        return True  # The package identity covers the complete database.
    expected = db.execute("SELECT value FROM metadata WHERE key='creator_registry_sha256'").fetchone()
    registry = repo/"Tools/assistant_knowledge/creator_topics.json"
    return bool(expected and registry.is_file() and file_digest(registry) == expected[0])


def checked_entry(repo, row, explicit=False):
    refs = json.loads(row["sources"])
    if (repo/".git").exists():
        try:
            if any(file_digest(repo/path) != digest for path,digest in zip(refs,json.loads(row["hashes"]))):
                return None
        except OSError:
            return None
    return Entry(row["key"], row["kind"], row["title"], row["answer"], refs, explicit)


def directory(repo, database, kinds):
    try:
        with closing(sqlite3.connect(database.resolve().as_uri()+"?mode=ro", uri=True)) as db:
            db.row_factory = sqlite3.Row
            if not registry_current(repo, db):
                return []
            placeholders = ",".join("?" for _ in kinds)
            return db.execute(f"SELECT * FROM creator_entries WHERE kind IN ({placeholders}) ORDER BY id", kinds).fetchall()
    except sqlite3.OperationalError:
        return []


@lru_cache(maxsize=256)
def facet_pattern(facet):
    # Literal phrases, with an optional trailing wildcard for inflections.
    alternatives = []
    for phrase in facet.split("|"):
        words = phrase.removesuffix("*").split()
        pattern = r"\s+".join(map(re.escape, words))
        alternatives.append(pattern + (r"\w*" if phrase.endswith("*") else ""))
    return re.compile(r"\b(?:" + "|".join(alternatives) + r")\b")


def focused_guides(repo, database, question, context=None):
    def normalize(value):
        return " ".join(re.findall(r"[a-z0-9]+", value.lower()))

    request = normalize(question)
    try:
        with closing(sqlite3.connect(database.resolve().as_uri()+"?mode=ro", uri=True)) as db:
            db.row_factory = sqlite3.Row
            if not registry_current(repo, db):
                return []
            rows = db.execute("SELECT e.*, f.facets FROM creator_focus f "
                              "JOIN creator_entries e ON e.key=f.entry_key ORDER BY e.id").fetchall()
    except sqlite3.OperationalError:
        return []  # Older databases can still use the original retrieval route.

    def matching_rows(text, field="direct"):
        selected = []
        for row in rows:
            facets = json.loads(row["facets"])
            if isinstance(facets, list):
                facets = {"direct": facets}
            rules = facets.get(field, [])
            if any(all(facet_pattern(f).search(text) for f in rule) for rule in rules):
                selected.append(row)
        return selected

    matches = matching_rows(request)
    if not matches and context:
        # Inherit a workspace only when a documented follow-up applies to the
        # current question and that same workspace was named or verified before.
        continuations = matching_rows(request, "followups")
        if continuations:
            previous = next((m["content"] for m in reversed(context["preceding"]) if m["role"]=="user"), "")
            owners = {r["key"] for r in matching_rows(normalize(previous))}
            if not owners:
                owners = {e.key for e in previous_entries(repo, database, context)}
            matches = [r for r in continuations if r["key"] in owners]
    if not matches:
        return []
    # If only one subject matched but the user also asks for a different task,
    # leave the complete request to the existing multipart evidence selector.
    if len(matches)==1:
        vocabulary = set(terms(matches[0]["answer"] + " " + matches[0]["aliases"]))
        parts = re.split(r"\b(?:and (?:also )?|as well as |while |plus )", request)
        if len(parts)>1:
            for part in parts:
                words = set(terms(part))
                if len(words)>=2 and not vocabulary.intersection(words) and not matching_rows(part):
                    return []
    verified = [checked_entry(repo,row) for row in matches]
    return verified if all(verified) else []


def named_script(question, repo, database):
    if not re.search(r"\b(?:lua|scripts?|stock|library|behaviou?rs?|default|properties|parameters?|events?|attach)\b", question, re.I):
        return None
    def normal(text):
        return " " + " ".join(re.findall(r"[a-z0-9]+", text.lower())) + " "
    query = normal(question)
    names = [(len(name), row) for row in directory(repo, database, ("script",))
             for name in [normal(row["title"])] if name in query and (len(name.split())>1 or
                 re.search(r"\b(?:lua|scripts?|stock|library|behaviou?rs?|actions?)\b",question,re.I))]
    if not names:
        return None
    longest = max(size for size, _ in names)
    matches = [row for size,row in names if size == longest]
    if len(matches) != 1:
        return None
    entry = checked_entry(repo, matches[0])
    return format_entries([entry]) if entry else None


def search_request(context, question):
    if not context:
        return question
    return {"latest_question": question, "preceding": [
        {"role": m["role"], "content": m["content"][:540]} for m in context["preceding"][-3:]]}


def requested_wizard(question, repo, database):
    words = set(terms(question))
    if not words.intersection({"wizard","tour","walkthrough"}):
        return None
    weapon = bool(words.intersection({"weapon","pistol","rifle","knife","handgun","melee"}))
    npc = bool(words.intersection({"npc","hostile","villain"}))
    player = bool(words.intersection({"player","fps","firstperson"}))
    owners = []
    if weapon and not (player and npc):
        owners.append("REN-NPC-WPN-001" if npc else "REN-WPN-WIZ-001")
    if words.intersection({"vehicle","van","aircraft","car","chassis","truck"}):
        owners.append("REN-VEH-WIZ-001")
    if words.intersection({"hud","interface","minimap","carousel"}) or "ui designer" in question.lower():
        owners.append("REN-UI-GUIDANCE-001")
    if len(owners)!=1:
        return None
    for row in directory(repo,database,("guide",)):
        if row["key"]==owners[0]:
            return checked_entry(repo,row,True)
    return None


def previous_entries(repo, database, context):
    if not context:
        return []
    reply = next((m["content"] for m in reversed(context["preceding"]) if m["role"]=="assistant"), "")
    if not reply:
        return []
    reply = " ".join(reply.split())
    found = []
    for row in directory(repo, database, ("guide","detail","control","script","passage")):
        # Match the text actually served, then revalidate the row. Conversation
        # text by itself never becomes a manual entry or a citation.
        excerpt = " ".join(row["answer"].split())
        if excerpt in reply:
            entry = checked_entry(repo, row)
            if entry:
                found.append((reply.index(excerpt), entry))
    return [entry for _,entry in sorted(found, key=lambda pair:pair[0])][:5]


def adjacent_control(question, prior):
    if not re.search(r"\b(?:button|control|guide|wizard|tour)\b",question,re.I):
        return None
    if not re.search(r"\b(?:again|neighbou?ring|beside|next to|sits|where exactly|called|adjacent)\b",question,re.I):
        return None
    matches = {}
    for entry in prior:
        for sentence in re.split(r"(?<=[.?!])\s+|\n",entry.answer):
            if re.search(r"\b(?:beside|next to|adjacent to)\b",sentence,re.I):
                matches.setdefault(sentence, entry.sources)
    if len(matches)==1:
        sentence,refs = next(iter(matches.items()))
        return sentence+" "+" ".join("[Source: "+ref+"]" for ref in refs)
    return None


@lru_cache(maxsize=512)
def guide_vocabulary(aliases, answer):
    names = frozenset(terms(" ".join(json.loads(aliases))))
    return names, names | frozenset(terms(answer))


def ranked_guides(repo, database, question):
    rows = directory(repo, database, ("guide","detail"))
    vocab = [guide_vocabulary(row["aliases"], row["answer"]) for row in rows]
    frequency = Counter(word for _, words in vocab for word in words)
    query = set(terms(question))
    weights = {word:math.log((len(rows)+1)/(count+1)) for word,count in frequency.items() if word in query}
    ranked = []
    for row,(names,words) in zip(rows,vocab):
        hits = query & words
        if not hits:
            continue
        score = sum(weights[w]*(1.6 if w in names else 1) for w in hits)
        ranked.append((score, row))
    ranked.sort(key=lambda pair:-pair[0])
    result = []
    for score,row in ranked[:4]:
        entry = checked_entry(repo, row)
        if entry:
            result.append((score,entry))
    return result


def select_topics(repo, database, question, port):
    # Individual controls remain searchable within their source. They do not
    # compete with workspace names in the initial semantic directory.
    # The entire audited topic directory fits the bundled model's context.
    # History can resolve a reference, but neither history nor model output supplies facts.
    rows = directory(repo, database, ("guide", "detail"))
    if not rows or not port:
        return []
    names = {}
    directory_lines = []
    for row in rows:
        aliases = json.loads(row["aliases"])
        directory_lines.append(row["title"]+" ("+", ".join(dict.fromkeys(aliases[1:3]+aliases[-2:]))+")")
        for alias in aliases:
            names.setdefault(alias.casefold(), row)
    try:
        labels = model_json(port, 5, "You are a librarian for Renegade Studio. Index of guide titles (aliases in parentheses):\n"+
            "\n".join(directory_lines)+"\nReturn a JSON array of the exact guide titles the reader needs. "
            "For separate tasks include a title for each, up to three. Resolve references from the earlier exchange "
            "only when relevant. Return [] for unrelated subjects. Copy labels only. Do not answer.", question, 65)
        if not isinstance(labels,list) or len(labels)>3 or not all(isinstance(label,str) for label in labels):
            return []
        selected = {}
        for label in labels:
            row = names.get(label.strip().casefold())
            if row and row["key"] not in selected:
                entry = checked_entry(repo, row)
                if entry:
                    selected[entry.key] = entry
        return list(selected.values())
    except (OSError, ValueError, KeyError, TypeError, IndexError):
        return []


def candidates(repo, database, question, *, broad=False):
    words = set(terms(question))
    if not words:
        return []
    expression = " OR ".join('"'+s+'"' for s in sorted(words))
    try:
        with closing(sqlite3.connect(database.resolve().as_uri()+"?mode=ro", uri=True)) as db:
            db.row_factory = sqlite3.Row
            if not registry_current(repo, db):
                return []
            rows = db.execute("""
                SELECT e.*,bm25(creator_search,8,1) AS rank FROM creator_search
                JOIN creator_entries e ON e.id=creator_search.rowid WHERE creator_search MATCH ?
                ORDER BY rank LIMIT 42""", (expression,)).fetchall()
    except sqlite3.OperationalError:
        return []  # Existing installations can still answer their original verified workflows.
    ranked = []
    for row in rows:
        aliases = [set(terms(s)) for s in json.loads(row["aliases"])]
        aliases = [a for a in aliases if a]
        if not aliases:
            continue
        full = max((len(a) for a in aliases if a <= words), default=0)
        overlap = words & set(terms(row["answer"]))
        title_hits = max(len(words & a) for a in aliases)
        if row["kind"] == "passage":
            generic = {"open","move","another","keep","select","set","choose","object","item","change",
                       "click","tool","edit","enable","save","place","use","show","control","option"}
            if not broad and not overlap - generic:
                continue
            # Generic UI words alone are poor evidence for a manual paragraph.
            if not broad and (len(overlap)<2 or (len(overlap)/len(words)<0.4 and len(overlap)<3)):
                continue
            confidence = 0.8 + min(1.0,len(overlap)/len(words)) + min(0.8,title_hits*.25)
        else:
            if not broad and not full and (title_hits<1 or len(overlap)<2 or len(overlap)/len(words)<0.5):
                continue
            confidence = 1.1 + min(3,full)*0.85 + min(3,title_hits)*0.22 + min(1,len(overlap)/len(words))
            if not broad and row["kind"]=="script" and not (full and (len(words)<4 or words & {"script","action","library","property","parameter"} or len(overlap)>=3)):
                continue
        if full == 1 and row["kind"] != "passage" and title_hits <= 1 and len(words)>2 and overlap <= {"player","weapon","character","object","script","control","effect","surface","studio","level"}:
            continue
        score = confidence + min(1.3,abs(row["rank"])/22)
        ranked.append((score, row))
    ranked.sort(key=lambda entry: (-entry[0], entry[1]["key"]))
    selected = []
    for _, row in ranked[:7]:
        explicit_topic = any(len(alias)>=2 and alias<=words for alias in
                             (set(terms(a)) for a in json.loads(row["aliases"])))
        entry = checked_entry(repo, row, explicit_topic)
        if entry:
            selected.append(entry)
    return selected


def model_json(port, timeout, instruction, data, max_tokens):
    payload = {"messages": [{"role":"system","content":instruction},
                            {"role":"user","content":json.dumps(data)}],
               "temperature":0, "max_tokens":max_tokens, "stream":False}
    request = Request(f"http://127.0.0.1:{port}/v1/chat/completions",
                      data=json.dumps(payload).encode(),headers={"Content-Type":"application/json"})
    with urlopen(request, timeout=timeout) as response:
        raw = response.read(16001)
    if len(raw)>16000:
        raise ValueError("Oversize model response")
    content = json.loads(raw)["choices"][0]["message"]["content"]
    return json.loads(content.strip())


def expand_query(question, port):
    try:
        result = model_json(port,4,
            "You translate a game creator's question into terms for a Renegade game-engine manual. "
            "Return a JSON array of up to six short search phrases. Include the original topic. "
            "E.g. wet shiny skin = material roughness metalness; walking over a dropped item = pickup collect on touch. "
            "For social chat or subjects outside game authoring return []. Do not answer the question.", question, 80)
        if isinstance(result,list) and len(result)<=6 and all(isinstance(p,str) and 0<len(p)<=64 for p in result):
            return " ".join(result)
    except (OSError, ValueError, KeyError, TypeError, IndexError):
        pass
    return ""


def choose_evidence(question, entries, port, timeout):
    """Qwen can select relevant evidence but cannot invent an editor control or a source."""
    extracts = [{"number":i, "topic":row.title, "passage":row.answer[:880]} for i,row in enumerate(entries[:7],1)]
    try:
        ids = model_json(port,timeout,
            "Return the numbers of manual passages useful for answering the reader, as a JSON array such as [1]. "
            "For two tasks include both useful passages, e.g. [2,4]. An implied answer counts. "
            "If all passages concern another subject return []. Choose at most three.",
            {"manual":extracts, "reader":question},24)
        if not isinstance(ids,list) or len(ids)>3 or any(type(i)!=int or not 1<=i<=len(extracts) for i in ids):
            return None
        return [entries[i-1] for i in dict.fromkeys(ids)]
    except (OSError, ValueError, KeyError, TypeError, IndexError):
        return None


def answer(repo, database, question, model_port=None, timeout=8, *, topics=None, context=None):
    entries = candidates(repo, database, question)
    if not model_port:
        return format_entries(entries[:1])
    request = search_request(context, question)
    if topics is None:
        topics = select_topics(repo, database, request, model_port)
    prior = previous_entries(repo, database, context)
    recall = adjacent_control(question, prior)
    if recall:
        return recall
    combined = context or len(topics)>1
    expanded = ""
    if combined or not entries:
        # Query expansion may propose controls. Its output is used only as search terms.
        expanded = expand_query(request, model_port)
    extra = candidates(repo,database,expanded,broad=True) if expanded else []
    facets = []
    if len(topics)>1:
        for part in re.split(r"\b(?:and|as well as|while|but|instead of|versus)\b", question, maxsplit=2, flags=re.I):
            if part != question and len(terms(part))>=2:
                facets.extend(candidates(repo,database,part)[:2])
    ranked = ranked_guides(repo, database, question)
    vocabulary_hits = [entry for score,entry in ranked if score >= 4.0]
    merged = {e.key:e for e in [*prior[:2], *topics, *vocabulary_hits[:2], *entries[:2], *facets, *extra[:2], *entries[2:]]}
    pool = list(merged.values())
    chosen = choose_evidence(request, pool, model_port, timeout) if pool else []
    lexical = {e.key for e in entries[:4]+facets+extra[:3]+vocabulary_hits[:2]}
    agreed = [e for e in topics if e.key in lexical]
    if chosen:
        if combined:
            chosen = list({e.key:e for e in [*chosen, *agreed]}.values())[:3]
        guides = [e for e in chosen if e.kind in {"guide","detail","control"}]
        if guides:
            lexical_keys = {e.key for e in [*entries[:3], *facets, *prior]}
            sources = {ref for guide in guides for ref in guide.sources}
            chosen = guides + [e for e in chosen if e not in guides and (sources.intersection(e.sources)
                               or (e.key in lexical_keys and len(set(terms(question)) & set(terms(e.answer)))>=3))]
        return format_entries(chosen)
    if agreed:
        return format_entries(agreed)
    same_lexical_guide = ranked and entries and ranked[0][1].key == entries[0].key
    if ranked and ranked[0][0] >= 6 and (same_lexical_guide or len(ranked)==1 or ranked[0][0] >= 1.6 * ranked[1][0]):
        return "The local guide for "+ranked[0][1].title+" says:\n"+format_entries([ranked[0][1]])
    if entries and entries[0].explicit and entries[0].kind in {"guide","detail","control"}:
        return format_entries(entries[:1])
    if len(topics)==1 and (not entries or topics[0].key in {e.key for e in entries} or
                           len(set(terms(question)) & set(terms(topics[0].answer)))>=2):
        # A single catalogue hit can still be useful when exact workflow steps
        # aren't documented. Show its scope explicitly, keeping all claims sourced.
        return "The local guide for " + topics[0].title + " says:\n" + format_entries(topics)
    return None


def format_entries(chosen):
    if not chosen:
        return None
    return "\n\n".join(row.answer+" "+" ".join("[Source: "+s+"]" for s in row.sources) for row in chosen)

DOCUMENT_QUERY = re.compile(r"^(?:please )?(?:search|find|look up|show me) (?:the )?(?:local )?(?:docs|documentation|manuals|documents|references)(?:\s+(?:about|on|for|covering))?\s+(.+)", re.I)


REFERENCE_LABEL = "Local reference excerpts, which can include historical PR notes:"


def document_matches(query, repo, database, *, explicit=False):
    words = set(terms(query))
    if not words:
        return []
    expression = " OR ".join('"'+word+'"' for word in sorted(words))
    with closing(sqlite3.connect(database.resolve().as_uri()+"?mode=ro",uri=True)) as db:
        rows = db.execute("""SELECT p.path,p.title,p.body,p.file_hash FROM passages_fts
                          JOIN passages p ON p.id=passages_fts.rowid WHERE passages_fts MATCH ?
                          ORDER BY bm25(passages_fts, 4, 1, 3) LIMIT 32""",(expression,)).fetchall()
    seen = set()
    results = []
    for path, title, body, digest in rows:
        if path in seen or len(body)<45 or body.lstrip().startswith("#"):
            continue
        if not explicit:
            if re.search(r"(?i)plan|requirements|handoff|audit|coverage|/evidence/|readiness|/releases/|contract",path):
                continue
            if len(words & set(terms(title+" "+body)))<2:
                continue
        if (repo/".git").exists() and (not (repo/path).is_file() or file_digest(repo/path) != digest):
            continue
        seen.add(path)
        results.append(Entry(path,"reference",title,title+"\n"+body,[path],False))
        if len(results)==5:
            break
    return results


def reference_answer(question, repo, database):
    match = DOCUMENT_QUERY.match(question.strip())
    if not match:
        return None
    entries = document_matches(match[1],repo,database,explicit=True)
    if not entries:
        return "I could not find a local document matching that search."
    return REFERENCE_LABEL+"\n\n"+format_entries(entries[:3])


def related_reference(question, query, repo, database, model_port):
    if not model_port:
        return None
    entries = document_matches(query,repo,database)
    chosen = choose_evidence(question,entries,model_port,4) if entries else None
    return REFERENCE_LABEL+"\n\n"+format_entries(chosen) if chosen else None
