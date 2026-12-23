"""The story: story/main.txt and story/side.txt -> src/story_gen.h (included once, from game.c).
   python3 tools/make_story.py src/story_gen.h

Lines of a script file:
  ; comment
  %INTRO GIVER                       the opening scene (its lines follow)
  @TITLE                             a new act starts with the next chapter
  # key | TITLE | GIVER | place | pay [| cost or HOME]      a job
  NAME: words                        said before the job starts (": words" is the narrator)
  > STEP(...)                        a step, one of the S_ macros of story_steps.h without the S_
  ~ NAME: words                      a scene in the middle of the job
  * NAME: words                      said while you drive, without stopping the game (shown during the next steps)
  = NAME: words                      a scene after the job
  [FLAG] or [!FLAG] before the words or the step: only if that choice was (not) made. Flags: FLAGS below
  %CHAIN DISTRICT | gift | opens after (a number of chapters, or a chapter's key) | who | where      a side story
  %PAID TITLE | pay                  work that can be done again and again

Words are wrapped to the dialogue box (two lines of 35 letters); a long speech becomes several pages."""
import re
import sys

FLAGS = dict(RICO=1, RUDY=2, TARAS=4, TRUTH=8, SELL=16, LOST=32)     # a set bit means: let go / told / sold; LOST: Roman has died
MODEL = dict(ROMAN="BOHDAN", MARTA="MARTA", DEE="DEE", MORAN="SUIT", JINX="GREEN", LEV="NAVY", ZOYA="WOMAN_B", RICO="SUIT",
             KANE="GREY", MERCER="SUIT", RUDY="RED", INES="WOMAN_A", DANNY="COP", TESTA="SUIT", BELLOSI="SUIT", PRYCE="SUIT",
             MISHA="WHITE", TARAS="GREY", PETYA="WHITE", IVO="NAVY", GUS="RED", BUCK="WHITE", VIVIAN="WOMAN_B", RUIZ="NAVY", LUIS="WHITE")
W = 35
GLYPHS = set("ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789 !$*+-./:?(),'><%")
errors = []


def err(where, what):
    errors.append("%s: %s" % (where, what))


def wrap(text, first=0):
    lines, cur, room = [], "", W - first
    for w in text.split():
        if len(cur) + len(w) + (cur != "") > room:
            lines.append(cur); cur = w; room = W
        else:
            cur += (" " if cur else "") + w
    return lines + [cur]


def split(text, pre=""):
    """pages of two lines (each page starts with pre), broken at the end of a sentence where one fits, never
    leaving a word or two alone on the last one"""
    pages, words = [], text
    while words:
        ls = wrap(pre + words)
        if len(ls) <= 2:
            pages.append(ls); break
        fit = " ".join(ls[:2])[len(pre):]
        ends = [m.end() for m in re.finditer(r"[.?!](?= )", fit + " ") if m.end() >= 20]
        ends = [e for e in ends if len(words) - e >= 14] or ends
        cut = max(ends, default=0)
        if not cut:
            cut = len(fit)
            if len(words) - cut < 14: cut = max([m.end() for m in re.finditer(r",(?= )", fit)] + [0])
            if cut < 20: cut = words.rindex(" ", 0, min(len(fit), len(words) * 2 // 3) + 1)
        pages.append(wrap(pre + words[:cut].strip())); words = words[cut:].strip()
    return pages


def cond(s, where):
    m = re.match(r"\[(!?)(\w+)\]\s*", s)
    if not m: return 0, s
    if m[2] not in FLAGS: err(where, "no such choice: " + m[2]); return 0, s[m.end():]
    return FLAGS[m[2]] | (128 if m[1] else 0), s[m.end():]


def speech(s, where):
    c, s = cond(s, where)
    m = re.match(r"([A-Z]*):\s*(.+)$", s)
    if not m: err(where, "who says this? " + s); return []
    who, text = m[1], m[2].replace('"', "'").strip()
    if who and who != "NIKO" and who not in MODEL: err(where, "unknown speaker " + who)
    for ch in set(text) - GLYPHS: err(where, "no letter %r in the game's font" % ch)
    return [(c, who, text)]


def cstr(s): return '"%s"' % s if s else "0"


def pages(sp):
    out = []
    for c, who, text in sp:
        for ls in split(text):
            out.append("{ %s, %s, %s, %d }" % ('"%s"' % who, cstr(ls[0]), cstr(ls[1] if len(ls) > 1 else ""), c))
    return out


def talk(sp):
    return ["{ 0, %s, %s, %d }" % (cstr(ls[0]), cstr(ls[1] if len(ls) > 1 else ""), c)
            for c, who, text in sp for ls in split(text, who + ": " if who else "")]


def actor(sp):
    """who stands there after a job: the first to speak in person (0: nobody). 'choice, if made, if not'"""
    def first(on, bit):
        for want in (True, False):              # someone who is there either way comes first
            for c, w, t in sp:
                if w and w != "NIKO" and not t.startswith("(ON THE") and (c == 0) == want and (c == 0 or (c & 127) != bit and not want or not (c & 128) == on and (c & 127) == bit):
                    return "PED_" + MODEL[w]
        return "0"
    bit = next((c & 127 for c, w, t in sp if c), 0)
    return "%d, { %s, %s }" % (bit, first(False, bit), first(True, bit))


jobs, acts, chains, paid, intro = [], [], [], [], None
job = None
for fn in ("story/main.txt", "story/side.txt"):
    for n, raw in enumerate(open(fn), 1):
        s, at = raw.strip(), "%s:%d" % (fn, n)
        if not s or s[0] == ";": continue
        if s.startswith("%INTRO"):
            job = intro = dict(giver=s.split()[1], intro=[], steps=[], after=[])
        elif s[0] == "@": acts.append((len(jobs), s[1:].strip()))
        elif s.startswith("%CHAIN"):
            chains.append([x.strip() for x in s[6:].split("|")] + [len(jobs)]); job = None
        elif s.startswith("%PAID"):
            t, p = [x.strip() for x in s[5:].split("|")]
            job = dict(title=t, giver=None, place="0, 0", pay=int(p), cost="0", intro=[], steps=[], after=[]); paid.append(job)
        elif s[0] == "#":
            f = [x.strip() for x in s[1:].split("|")]
            if f[2] not in MODEL: err(at, "unknown giver " + f[2])
            job = dict(key=f[0], title=f[1], giver=f[2], place=f[3], pay=int(f[4]), cost=(f + ["0"])[5].replace("HOME", "COST_HOME"),
                       intro=[], steps=[], after=[], chain=len(chains))
            if len(f[1]) > 26: err(at, "title too long")
            jobs.append(job)
        elif s[0] == "=": job["after"] += speech(s[1:].strip(), at)
        elif s[0] == ">":
            c, t = cond(s[1:].strip(), at)
            if not re.match(r"[A-Z]+\(.*\)$", t): err(at, "not a step: " + t)
            for q in re.findall(r'"([^"]*)"', t):
                if len(q) > W: err(at, "%d letters: %s" % (len(q), q))
                for ch in set(q) - GLYPHS: err(at, "no letter %r in the game's font" % ch)
            job["steps"].append(("step", c, t))
        elif s[0] in "~*":
            kind = "say" if s[0] == "~" else "talk"
            sp = speech(s[1:].strip(), at)
            if job["steps"] and job["steps"][-1][0] == kind: job["steps"][-1][2].extend(sp)
            else: job["steps"].append((kind, 0, sp))
        else: job["intro"] += speech(s, at)

nmain = sum(1 for j in jobs if j["chain"] == 0)
key = {j["key"]: i for i, j in enumerate(jobs)}
if len(key) != len(jobs): err("keys", "a key is used twice")
if errors:
    sys.exit("\n".join(errors))

o = ["/* generated by tools/make_story.py from story/main.txt and story/side.txt: edit those, not this */", '#include "story_steps.h"']
o += ["#define FLAG_%s %d" % f for f in FLAGS.items()]
o += ["enum { %s, M_RACE, M_RUN, NJOBS };" % ", ".join("M_" + j["key"].upper() for j in jobs), "#define NMAIN %d" % nmain, "#define NCHAINS %d" % (len(chains) + 1)]
says, defs, talks, rides = [], [], [], []


def table(name, rows): o.append("static const Page %s[] = {\n    %s };" % (name, ",\n    ".join(rows)))


table("st_intro", pages(intro["intro"]))
for i, j in enumerate(jobs + paid):
    k = "j%d" % i
    if j["intro"]: table(k + "p", pages(j["intro"]))
    if j["after"]: table(k + "a", pages(j["after"]))
    st = []
    for kind, c, what in j["steps"]:
        if kind == "say":
            table("say%d" % len(says), pages(what)); st.append("S_SAY(%d)" % len(says)); says.append(1)
        elif kind == "talk":
            table("talk%d" % len(talks), talk(what)); st.append("S_TALK(%d)" % len(talks)); talks.append(1)
        else:
            if c: st.append("S_IF(%d)" % c)
            st.append("S_" + re.sub(r"\b(%s)\b(?=[,)])" % "|".join(FLAGS), r"FLAG_\1", what) if re.match("CHOICE|FORK|FLAG", what) else "S_" + what)
    o.append("static const Step %ss[] = {\n    %s };" % (k, ",\n    ".join(st)))
    ride = False                                # the giver comes along: named in the first drive, or talks on the way
    for kind, c, what in j["steps"]:
        if kind == "talk": ride = ride or any(w == j["giver"] and not t.startswith("(") for c, w, t in what)
        elif kind == "step" and what.startswith("GIVE"): continue
        else:
            ride = kind == "step" and what.startswith("GO(F_CAR") and (ride or bool(re.search(r'"[^"]*\b%s\b(?!\')' % j["giver"], what.split(",", 1)[1]))); break
    if ride: rides.append(j.get("key"))
    defs.append('{ "%s", %s, %d, %s, %s, %s, NSTEPS(%ss), %ss, %d, %s, %s, %s, %s }' % (
        j["title"], "PED_" + MODEL[j["giver"]] if j["giver"] else "0", ride, j["place"], k + "p" if j["intro"] else "0",
        "NPAGES(%sp)" % k if j["intro"] else "0", k, k, j["pay"], k + "a" if j["after"] else "0",
        "NPAGES(%sa)" % k if j["after"] else "0", actor(j["after"]), j["cost"]))
for nm, a in (("say", says), ("talk", talks)):
    o.append("static const PageList story_%ss[] = {\n    %s };" % (nm, ", ".join("{ %s%d, NPAGES(%s%d) }" % (nm, i, nm, i) for i in range(len(a)))))
o.append("static const MissionDef story_defs[NJOBS] = {\n    %s };" % ",\n    ".join(defs))
o.append("static const struct { u8 at; const char *title; } acts[] = { %s };" % ", ".join('{ %d, "%s" }' % a for a in acts))
ch = ["{ 0, NMAIN, 0, NM_D_OLDTOWN, 0, 0, 0 }"]
for i, (dist, gift, opens, who, where, first) in enumerate(chains):
    n = (chains[i + 1][-1] if i + 1 < len(chains) else len(jobs)) - first
    opens = int(opens) if opens.isdigit() else key[opens] + 1
    for q in (who, where):
        if len(q) > W: sys.exit("too long: " + q)
    gift = "32 + " + gift.split()[1] if gift.startswith("OUTFIT") else gift
    ch.append('{ %d, %d, %d, NM_D_%s, %s, "%s", "%s" }' % (first, n, opens, dist, gift, who, where))
o.append("static const Chain chains[NCHAINS] = {\n    %s };" % ",\n    ".join(ch))
open(sys.argv[1], "w").write("\n".join(o) + "\n")

words = sum(len(t.split()) for j in jobs + [intro] for sp in [j["intro"], j["after"]] + [w for k, c, w in j["steps"] if k != "step"] for c, who, t in sp)
print("story: %d main chapters, %d side jobs, %d scenes on the way, %d drives with talk, %d words" % (nmain, len(jobs) - nmain, len(says), len(talks), words))
print("the giver rides along in:", " ".join(rides))
