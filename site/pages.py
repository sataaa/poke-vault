"""The site's other pages: one for each thing people look for (PAGES), and the player's guide made
from docs/guide.md. Each has the home page's head, top bar and footer. Used by build.py."""
import html
import re

# slug: (title, description, heading, lead, picture, [(heading, [paragraph or [list items]])], questions)
# A dict in place of a paragraph is {picture: caption}: each stands there with its caption.
# Text may hold `code`, **bold** and [links](address); an address without "https:" is from the site's root.
PAGES = {
    "link-cable": (
        "Trade Pokémon between emulated games on one PC: Poke Vault's link cable",
        "How to trade and battle between Red, Blue, Yellow, Gold, Silver, Crystal, Ruby, Sapphire, Emerald, FireRed and LeafGreen on one Windows PC, with a link cable you plug in with a click.",
        "Trade Pokémon on one PC, over a link cable",
        "Poke Vault runs two Pokémon games side by side and joins them with a link cable. You talk to the receptionist in the Pokémon Center and trade as you did on two Game Boys, with both games on your screen.",
        "cable",
        [
            ("Which games can trade with each other", [[
                "**Red, Blue, Yellow, Gold, Silver and Crystal:** any two of the six, to trade and battle, first generation with second too (through the Time Capsule).",
                "**Ruby, Sapphire, Emerald, FireRed and LeafGreen:** any two of the five, in the Cable Club.",
                "**Pokémon Trading Card Game and Trading Card Game 2:** two copies of the same game, each with its own save.",
                "**Colosseum, XD and Box:** with a Game Boy Advance game in port 2, as on the GameCube.",
            ], {"copies": "A second copy of the Trading Card Game, with its own save."}]),
            ("How to trade", [[
                "Start one game, then click the other cartridge and choose **Start connected to** the first. For two games that already run, open either one's menu and choose **Connect link cable**.",
                "In both games, go to a Pokémon Center and talk to the receptionist of the Cable Club.",
                "Trade or battle. Press F1–F4 to go from one game to the other.",
                "Click the cable to unplug it. Both saves are kept in your library, with a backup of each.",
            ]]),
            ("Good to know", [
                "Red and Blue lose their Super Game Boy colours while a cable is in, because they restart on the emulator that has a cable. The Game Boy Advance games restart for the cable too. Poke Vault asks first: save in the game before you say yes.",
                "The trade is the game's own, so evolutions by trade work: Kadabra, Machoke, Graveler and Haunter evolve as they should.",
            ]),
        ],
        [
            ("Can I trade with a friend over the internet?", "No. The cable joins two games on the same PC, and nothing leaves it."),
            ("Do RetroAchievements stay on while I trade?", "In the Game Boy and Game Boy Color games, yes, in hardcore too. The Game Boy Advance games have achievements off while they are linked, and back on afterwards."),
        ],
    ),
    "event-pokemon": (
        "Event Pokémon without save editing: Mew, Celebi and DS Mystery Gifts in Poke Vault",
        "Get event Pokémon such as Mew, Celebi, Darkrai, Arceus and Victini in your own save, by the games' own trades and Mystery Gift, without editing the save.",
        "Event Pokémon, the way the games received them",
        "Some Pokémon were only given away at events that ended years ago. Poke Vault gives them again: by a real trade over the link cable, or by the game's own Mystery Gift. Your save file is never edited.",
        "wheel",
        [
            ("What you can get", [[
                "**Red, Blue and Yellow:** Mew, and a Pikachu that knows Surf, by trade.",
                "**Gold, Silver and Crystal:** Celebi and the Pokémon Center New York gifts, eggs with special moves among them, by trade.",
                "**FireRed and LeafGreen:** the Aurora Ticket to Birth Island and Deoxys, with your own dump of its event cartridge.",
                "**Diamond, Pearl and Platinum:** Darkrai, Shaymin, Arceus, Manaphy, the Member Card, Oak's Letter, the Secret Key and more, by Mystery Gift.",
                "**HeartGold and SoulSilver:** Mew, Eevee, Celebi, Jirachi, Ash's Pikachu, shiny Raikou, Entei and Suicune, and the Enigma Stone (Latias or Latios).",
                "**Black, White, Black 2 and White 2:** Meloetta, Keldeo, Zoroark, the Liberty Pass (Victini) and more.",
            ]]),
            ("One spin a day", [
                "A wheel picks your gift from the ones your save doesn't have yet. You get one spin a day, for all your games together, and each gift once per save. The prize waits for you until you collect it.",
            ]),
            ("How to get one", [[
                "Start the game, open its handheld's menu and choose **Get an event Pokémon** or **Get an event gift**.",
                "Spin the wheel, then press the button that downloads and connects your prize.",
                "In the Game Boy games, trade at the Cable Club: the Pokémon you send is gone for good, as at the events. In the DS games, choose **MYSTERY GIFT**, **RECEIVE GIFT** and **GET VIA NINTENDO WFC**.",
            ], "The DS games check that they talk to Nintendo's service, which closed in 2014. Poke Vault answers in its place, on your PC only. It needs a certificate from your own Wii, once; [the guide](guide/#mystery-gift-over-wi-fi-diamond-to-white-2) says which."]),
        ],
        [
            ("Is my save edited?", "No. The Pokémon arrives by the game's own trade or Mystery Gift, and the game itself saves it."),
            ("Do RetroAchievements stay on?", "Yes, in hardcore too, except for the Aurora Ticket, which has them off while its cartridge is connected. A few gifts lock achievements of a save, such as Mew in Blue; Poke Vault warns you before you take one."),
        ],
    ),
    "retroachievements": (
        "RetroAchievements for the Pokémon games on Windows, set up for you: Poke Vault",
        "Play the Pokémon games with RetroAchievements in official RetroArch and Dolphin: sign in once, hardcore by default, with badges, challenges and progress shown while you play.",
        "RetroAchievements for the Pokémon games",
        "Sign in once and every supported Pokémon game plays with its achievements, from the Game Boy to the Nintendo DS and the GameCube. Poke Vault sets up RetroArch and Dolphin for you, exactly as their teams release them.",
        "challenge",
        [
            ("Challenges while you are in them", [
                "Some achievements are a challenge: cross a cave without Flash, win without healing. When one starts, its badge drops on a strap beside the handheld, with its name and rule for five seconds. Then the badge stays alone, in a gold glow, for as long as the challenge lasts. Lose it and the badge turns grey, says **Challenge over** and falls off. Win it and you get the unlock.",
                "It never covers the game. The emulator decides everything: Poke Vault only shows what RetroArch or Dolphin says.",
                {"challenge-tv": "The same for a GameCube game: the badge hangs from the TV, clear of the controller.",
                 "challenge-full": "In fullscreen, the badge uses the black margin."},
            ]),
            ("Counts as they go up", [
                "Some achievements count: catch 129, win 100 battles. When the count goes up, the badge comes down with the new number and a bar, and goes after four seconds.",
                {"count": "A challenge still under way, and a count that just went up."},
            ]),
            ("Unlocks", [
                "An unlock shows its badge, title and description, placed clear of the game's picture. The frame says how you earned it: gold for hardcore, silver for softcore.",
                {"unlock": "An unlock, above the game."},
            ]),
            ("The Badge Case and the Trainer Card", [
                "**The Badge Case** lists a game's achievements, with the ones under way first, then the ones you have. Filter it to what is missing or to what can be missed for good, and sort it by rarity or points.",
                "**The Trainer Card** shows your points and your progress across all the games.",
                {"badge-case": "The Badge Case beside the shelf.", "trainer-card": "The Trainer Card."},
                "The achievements in these pictures are made up, badges included. In the app you see the real ones.",
            ]),
            ("How to start", [[
                "Make a free account at [retroachievements.org](https://retroachievements.org/).",
                "In Poke Vault, open **Settings → RetroAchievements** and sign in.",
                "Start a game. Hardcore is the default; softcore is one switch away.",
            ]]),
            ("What it does with your account", [
                "Your password is sent once, to RetroAchievements, and never stored. Poke Vault keeps only the sign-in token, encrypted for your Windows account.",
            ]),
        ],
        [
            ("Does fast-forward turn achievements off?", "No. RetroAchievements allows fast-forward, in hardcore too."),
            ("Why does a game say achievements are off?", "Its dump may not be one that RetroAchievements knows, it may be linked with another Game Boy Advance game, or it may be a second copy of a game that already runs. See [the guide](guide/#retroachievements)."),
        ],
    ),
}


def inline(text, root):
    out, parts = [], re.split(r"(`[^`]*`)", text)
    for p in parts:
        if len(p) > 1 and p[0] == "`" and p[-1] == "`":
            out.append(f"<code>{html.escape(p[1:-1])}</code>")
            continue
        p = html.escape(p, quote=False)
        p = re.sub(r"\*\*(.+?)\*\*", r"<strong>\1</strong>", p)
        out.append(p)
    s = "".join(out)

    def link(m):
        to = m.group(2)
        return f'<a href="{html.escape(to if re.match(r"https?:|#", to) else root(to))}">{m.group(1)}</a>'
    return re.sub(r"\[([^\]]+)\]\(([^)\s]+)\)", link, s)


def slug(heading):
    s = re.sub(r"[^\w\- ]", "", heading.strip().lower(), flags=re.UNICODE)
    return s.replace(" ", "-")


def markdown(text, root):
    """The guide's Markdown: headings, paragraphs, lists (one level inside another), tables and code blocks."""
    out, lines, i, toc = [], text.splitlines(), 0, []
    item = re.compile(r"(\s*)(?:[-*]|\d+\.)\s+(.*)")
    while i < len(lines):
        ln = lines[i]
        if not ln.strip():
            i += 1
        elif ln.startswith("```"):
            j = i + 1
            while j < len(lines) and not lines[j].startswith("```"):
                j += 1
            out.append("<pre><code>" + html.escape("\n".join(lines[i + 1:j])) + "</code></pre>")
            i = j + 1
        elif m := re.match(r"(#{1,6})\s+(.*)", ln):
            n, t = len(m.group(1)), m.group(2)
            if n == 2:
                toc.append((slug(t), t))
            out.append(f'<h{n} id="{slug(t)}">{inline(t, root)}</h{n}>')
            i += 1
        elif ln.startswith("|"):
            rows = []
            while i < len(lines) and lines[i].startswith("|"):
                rows.append([c.strip() for c in lines[i].strip().strip("|").split("|")])
                i += 1
            body = [r for r in rows[1:] if not all(re.fullmatch(r":?-+:?", c) for c in r)]
            out.append('<div class="table"><table><thead><tr>' + "".join(f"<th>{inline(c, root)}</th>" for c in rows[0]) + "</tr></thead><tbody>" +
                       "".join("<tr>" + "".join(f"<td>{inline(c, root)}</td>" for c in r) + "</tr>" for r in body) + "</tbody></table></div>")
        elif item.match(ln):
            kind = "ol" if re.match(r"\s*\d", ln) else "ul"
            out.append(f"<{kind}>")
            deep = False
            while i < len(lines) and (m := item.match(lines[i])):
                inner = len(m.group(1)) >= 2
                if inner != deep:
                    out.append("<ul>" if inner else "</ul>")
                    deep = inner
                out.append(f"<li>{inline(m.group(2), root)}</li>")
                i += 1
                while i < len(lines) and not lines[i].strip() and i + 1 < len(lines) and item.match(lines[i + 1]):
                    i += 1
            if deep:
                out.append("</ul>")
            out.append(f"</{kind}>")
        else:
            j = i
            while j < len(lines) and lines[j].strip() and not re.match(r"#|\||```", lines[j]) and not (j > i and item.match(lines[j])):
                j += 1
            out.append(f"<p>{inline(' '.join(lines[i:j]), root)}</p>")
            i = j
    return "\n".join(out), toc


def shell(home, base, name, title, description, main):
    """The home page with another head and middle; its addresses lead one folder up."""
    page = home[:home.index('<main id="main">')] + '<main id="main">\n' + main + "\n</main>" + home[home.index("</main>") + len("</main>"):]
    head_end = page.index("</head>")
    head, rest = page[:head_end], page[head_end:]
    old_title = re.search(r"<title>(.*?)</title>", head).group(1)
    head = head.replace(old_title, html.escape(title))
    old_text = re.search(r'<meta name="description" content="([^"]*)"', head).group(1)
    head = head.replace(old_text, html.escape(description))
    for prop in ("og:description", "twitter:description", "twitter:title"):
        text = title if prop.endswith("title") else description
        head = re.sub(rf'(<meta (?:property|name)="{prop}" content=")[^"]*', lambda m, t=text: m.group(1) + html.escape(t), head)
    for a in (f'rel="canonical" href="{base}', f'property="og:url" content="{base}'):
        head = head.replace(a + '"', a + name + '/"')
    head = re.sub(r"<script type=\"application/ld\+json\">.*?</script>\n?", "", head, flags=re.S) # the app's, on the home page
    head = re.sub(r"<meta name=\"google-site-verification\"[^>]*>\n?", "", head)
    page = head + rest
    page = re.sub(r'\b(href|src|srcset)="(?!https?:|#|\.\./|mailto:)(\./)?', r'\1="../', page)
    return re.sub(r'href="#(?!main")(features|download|games|faq)"', r'href="../#\1"', page)


def feature_page(name, shot):
    """`shot(picture, caption, eager)` gives a picture's HTML."""
    title, description, heading, lead, first, sections, questions = PAGES[name]
    root = lambda to: to
    out = [f'  <article class="page">\n    <h1>{html.escape(heading)}</h1>\n    <p class="lead">{inline(lead, root)}</p>',
           f'    <div class="shot">{shot(first, heading, True)}</div>']
    for head, blocks in sections:
        out.append(f'    <h2 id="{slug(head)}">{html.escape(head)}</h2>')
        for b in blocks:
            if isinstance(b, dict):
                out += [f"    <figure>{shot(p, caption)}<figcaption>{html.escape(caption)}</figcaption></figure>" for p, caption in b.items()]
            elif isinstance(b, list):
                kind = "ol" if head.startswith("How to") else "ul"
                out.append(f"    <{kind}>" + "".join(f"<li>{inline(t, root)}</li>" for t in b) + f"</{kind}>")
            else:
                out.append(f"    <p>{inline(b, root)}</p>")
    out.append('    <h2 id="questions">Questions</h2>')
    out += [f"    <h3>{html.escape(q)}</h3>\n    <p>{inline(a, root)}</p>" for q, a in questions]
    out.append('    <h2 id="get">Get Poke Vault</h2>\n    <p>Poke Vault is free and open source, for Windows 10 and 11. No games are included: you bring your own dumps.</p>\n'
               '    <div class="actions left"><a class="pill primary" href="./#download">Download for Windows</a><a class="pill secondary" href="guide/">Player\'s guide</a></div>')
    others = "".join(f'<li><a href="{n}/">{html.escape(PAGES[n][2])}</a></li>' for n in PAGES if n != name)
    out.append(f'    <h2 id="more">More</h2>\n    <ul>{others}</ul>\n  </article>')
    return title, description, "\n".join(out)


def guide_page(text, repo_url):
    def root(to):
        path, _, anchor = to.partition("#")
        path = re.sub(r"^(\.\./)+", "", path) if path.startswith("../") else "docs/" + path
        return f"{repo_url}/blob/main/{path}" + (f"#{anchor}" if anchor else "")
    body, toc = markdown(text, root)
    contents = "".join(f'<li><a href="#{i}">{html.escape(t)}</a></li>' for i, t in toc)
    at = body.index("</h1>") + len("</h1>")
    return ("Poke Vault player's guide: controls, link cable, saves, RetroAchievements and settings",
            "Everything Poke Vault does: starting games, controllers, link cable trades, event Pokémon, Pokémon Stadium with your saves, GameCube games, RetroAchievements, saves and settings.",
            f'  <article class="page guide">\n{body[:at]}\n<nav class="toc" aria-label="Contents"><ul>{contents}</ul></nav>\n{body[at:]}\n  </article>')
