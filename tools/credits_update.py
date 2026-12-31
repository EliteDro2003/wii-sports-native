#!/usr/bin/env python3
"""Updates the credits screen with the current data of GitHub.

    python tools/credits_update.py            # update names, photos and new people
    python tools/credits_update.py --check    # only say what would change
    python tools/credits_update.py --photos   # do not look for new people

It needs the GitHub CLI (gh), signed in. It reads public data only, and changes
nothing on GitHub. This is what it does:

  - An account with another name now gets its new name.
  - A photo that changed is downloaded again.
  - New people are added at the end of their stage: who has a commit in the decompilation
    or in a reference, a fork with commits of their own, or an open pull request.

It never removes anybody and keeps all notes. To keep somebody out, replace the line of
the person in assets/credits/credits.txt with "-name". Look at "git diff" before a commit.
"""

import argparse
import json
import os
import shutil
import subprocess
import sys
import urllib.request
from concurrent.futures import ThreadPoolExecutor

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
FOLDER = os.path.join(ROOT, "assets", "credits")
BUILT = os.path.join(ROOT, "build", "64-Release", "credits")
KINDS = {b"\x89PNG": ".png", b"\xff\xd8\xff": ".jpg", b"GIF8": ".gif"}  # What the credits screen can read
SIZE = 128

DECOMPILATION = "doldecomp/ogws"
FORKED = ("doldecomp/ogws", "kiwi515/ogws")
REFERENCES = {
    "doldecomp/forecast": "Forecast Channel",
    "Nikman800/wiiplay": "Wii Play",
    "akiramusic000/Rhae": "Rhae (Wii Play)",
    "revvmp/pokemon-rumble-decomp": "Pokemon Rumble",
    "Hottuck71/SportsRecomp": "SportsRecomp",
}
STAGES = {"Decompilation": "decompilation", "Forks and proposals": "fork", "References": "reference"}
BOTS = {"copilot", "actions-user", "web-flow", "github-actions", "dependabot"}

HISTORY = """query($owner: String!, $name: String!, $after: String) {
  repository(owner: $owner, name: $name) { defaultBranchRef { target { ... on Commit {
    history(first: 100, after: $after) {
      pageInfo { hasNextPage endCursor }
      nodes { authors(first: 10) { nodes { user { login } } } }
    } } } } } }"""


class GitHubError(Exception):
    """GitHub did not answer, or said no. The text has the reason"""


def gh(*args, partial=False):
    """The answer of "gh api". With partial, also one that lacks some accounts"""
    for attempt in range(3):
        try:
            done = subprocess.run(["gh", "api", *args], capture_output=True, text=True, encoding="utf-8", timeout=60)
        except FileNotFoundError:
            sys.exit("gh is missing. Install the GitHub CLI from https://cli.github.com and run: gh auth login")
        except subprocess.TimeoutExpired:
            continue
        if done.returncode == 0 or (partial and '"data"' in done.stdout):
            return json.loads(done.stdout)
        if "HTTP 404" in done.stderr or "HTTP 401" in done.stderr:
            break
    else:
        raise GitHubError(f"no answer to: gh api {args[0]}")
    raise GitHubError(done.stderr.strip())


def is_person(login):
    """No bot, and no commit without an account"""
    return bool(login) and not login.endswith("[bot]") and login.lower() not in BOTS


def get_authors(repository):
    """Everybody with a commit, also as co-author, the ones with the most first"""
    owner, name = repository.split("/")
    counts = {}
    after = []
    while True:
        answer = gh("graphql", "-f", f"query={HISTORY}", "-f", f"owner={owner}", "-f", f"name={name}", *after)
        history = answer["data"]["repository"]["defaultBranchRef"]["target"]["history"]
        for commit in history["nodes"]:
            for author in commit["authors"]["nodes"]:
                login = (author["user"] or {}).get("login")
                if is_person(login):
                    counts[login] = counts.get(login, 0) + 1
        if not history["pageInfo"]["hasNextPage"]:
            return sorted(counts, key=lambda n: -counts[n])
        after = ["-f", f"after={history['pageInfo']['endCursor']}"]


def get_pages(path):
    """All entries of a list, which GitHub gives in parts of 100"""
    found = []
    page = 1
    while True:
        part = gh(f"{path}{'&' if '?' in path else '?'}per_page=100&page={page}")
        found += part
        if len(part) < 100:
            return found
        page += 1


def has_own_commits(fork):
    """Whether the owner of a fork wrote something that the original does not have"""
    owner = fork["owner"]["login"]
    try:
        compared = gh(f"repos/{DECOMPILATION}/compare/master...{owner}:{fork['name']}:{fork['default_branch']}")
    except GitHubError as error:
        if "404" in str(error):  # It has no history in common
            return False
        raise
    return any((c["author"] or {}).get("login") == owner for c in compared["commits"])


def find_people(pool):
    """The people of each stage as (name, what they did)"""
    authors = pool.submit(get_authors, DECOMPILATION)
    references = {pool.submit(get_authors, r): what for r, what in REFERENCES.items()}
    pulls = pool.submit(get_pages, f"repos/{DECOMPILATION}/pulls?state=open")
    forks = [f for r in FORKED for f in get_pages(f"repos/{r}/forks") if is_person(f["owner"]["login"])]
    own = list(pool.map(has_own_commits, forks))
    return {
        "Decompilation": [(n, "commits") for n in authors.result()],
        "Forks and proposals": [(f["owner"]["login"], f"fork: {f['name']}") for f, o in zip(forks, own) if o] +
                               [(p["user"]["login"], "open proposal") for p in pulls.result()
                                if p["user"] and is_person(p["user"]["login"])],
        "References": [(n, what) for future, what in references.items() for n in future.result()],
    }


def get_profiles(names):
    """The name, number and photo of each account, or None if there is no such account"""
    query = "{" + "".join(
        f'a{i}: repositoryOwner(login: "{n}") {{ login avatarUrl(size: {SIZE}) '
        "... on User { databaseId } ... on Organization { databaseId } } " for i, n in enumerate(names)) + "}"
    data = gh("graphql", "-f", f"query={query}", partial=True)["data"]
    return {n: data[f"a{i}"] for i, n in enumerate(names)}


def get_profile_by_number(number):
    """For an account that has changed its name: the number stays. None if it is gone"""
    try:
        found = gh(f"user/{number}")
    except GitHubError as error:
        if "404" in str(error):
            return None
        raise
    return get_profiles([found["login"]])[found["login"]]


def name_of(line):
    """The account of a line of the list, or None"""
    line = line.strip()
    return None if not line or line[0] in "#[*-" else line.split("|")[0].strip()


def photos(folder, name):
    """The photo of an account. More than one if an old one has another file type"""
    return [p for p in (os.path.join(folder, name + kind) for kind in KINDS.values()) if os.path.exists(p)]


def download(url):
    """A photo, as its file type and its bytes"""
    request = urllib.request.Request(url, headers={"User-Agent": "credits-update"})
    with urllib.request.urlopen(request, timeout=30) as answer:
        data = answer.read()
    kind = next((k for start, k in KINDS.items() if data.startswith(start)), None)
    if kind is None:
        raise OSError("not a picture that the credits can show")
    return kind, data


def add_people(lines, found):
    """Puts new people at the end of their stage"""
    known = {(name_of(line) or line.strip()[1:].split("|")[0].strip()).lower() for line in lines
             if name_of(line) or line.startswith("-")}
    new = {}
    for stage, people in found.items():
        for name, what in people:
            if name.lower() not in known:
                new.setdefault(name, {}).setdefault(stage, what)
    for name, stages in new.items():
        first, *others = stages
        line = f"{name} | {'; '.join(stages.values())}"
        if others:
            line += f" | also {', '.join(STAGES[s] for s in others)}"
        if f"[{first}]" not in lines:
            sys.exit(f"credits.txt has no stage [{first}]")
        at = lines.index(f"[{first}]") + 1
        while at < len(lines) and lines[at].strip() and not lines[at].startswith("["):
            at += 1
        lines.insert(at, line)
        print(f"new in {first}: {name} ({', '.join(stages.values())})")
    return len(new)


def main():
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--check", action="store_true", help="only say what would change")
    parser.add_argument("--photos", action="store_true", help="do not look for new people")
    parser.add_argument("--folder", default=FOLDER, help="where credits.txt is, for tests")
    args = parser.parse_args()

    list_path = os.path.join(args.folder, "credits.txt")
    data_path = os.path.join(args.folder, "accounts.json")
    with open(list_path, encoding="ascii") as f:
        lines = f.read().split("\n")
    accounts = {}
    if os.path.exists(data_path):
        with open(data_path, encoding="ascii") as f:
            accounts = json.load(f)
    old_lines, old_accounts = list(lines), json.dumps(accounts)
    changes = 0
    problems = []

    with ThreadPoolExecutor(8) as pool:
        future = None if args.photos else pool.submit(find_people, ThreadPoolExecutor(8))
        listed = get_profiles([n for n in map(name_of, lines) if n])
        found = future.result() if future else {}  # An error comes before the first change of a file

        # First the names, so that nobody is added again under a new one
        profiles = {}
        for name, profile in listed.items():
            number = accounts.get(name, {}).get("id")
            if number and (profile is None or profile["databaseId"] != number):
                profile = get_profile_by_number(number)  # Somebody else can have the old name now
            if profile is None:
                problems.append(f"{name}: there is no such account any more. The line and the photo stay")
                continue
            current = profile["login"]
            if current != name:
                print(f"new name: {name} is {current} now")
                changes += 1
                at = next(i for i, line in enumerate(lines) if name_of(line) == name)
                lines[at] = current + lines[at].strip()[len(name):]
                if name in accounts:
                    accounts[current] = accounts.pop(name)
                if not args.check:
                    for path in photos(args.folder, name):
                        os.replace(path, os.path.join(args.folder, current + os.path.splitext(path)[1]))
            profiles[current] = profile

        if found:
            changes += add_people(lines, found)
            missing = [n for n in map(name_of, lines) if n and n not in profiles and n not in
                       {p.split(":")[0] for p in problems}]
            if missing:
                profiles.update({p["login"]: p for p in get_profiles(missing).values() if p})

        # The address of a photo changes with the photo
        wanted = [n for n, p in profiles.items() if accounts.get(n, {}).get("photo") != p["avatarUrl"] or
                  not (photos(args.folder, n) or args.check)]
        loads = {n: pool.submit(download, profiles[n]["avatarUrl"]) for n in wanted}
        for name, load in loads.items():
            try:
                kind, data = load.result()
            except OSError as error:
                problems.append(f"{name}: no new photo, {error}")
                continue
            old = photos(args.folder, name)
            same = False
            if len(old) == 1 and old[0].endswith(kind):
                with open(old[0], "rb") as f:
                    same = f.read() == data
            if not same:
                print(f"{'new' if old else 'first'} photo: {name}")
                changes += 1
                if not args.check:
                    for path in old:
                        os.remove(path)
                    with open(os.path.join(args.folder, name + kind), "wb") as f:
                        f.write(data)
            accounts[name] = {"id": profiles[name]["databaseId"], "photo": profiles[name]["avatarUrl"]}

    people = [n for n in map(name_of, lines) if n]
    accounts = {n: accounts[n] for n in people if n in accounts}
    if not args.check:
        if lines != old_lines:
            with open(list_path, "w", encoding="ascii", newline="\n") as f:
                f.write("\n".join(lines))
        if json.dumps(accounts) != old_accounts:
            with open(data_path, "w", encoding="ascii", newline="\n") as f:
                json.dump(accounts, f, indent=1)
                f.write("\n")
        if args.folder == FOLDER and os.path.isdir(BUILT):
            shutil.rmtree(BUILT)  # So that the next start of the program shows it
            shutil.copytree(FOLDER, BUILT)
    for problem in problems:
        print(f"look at this: {problem}")
    print(f"{len(people)} people, {changes} changes{' to make' if args.check else ''}")


if __name__ == "__main__":
    try:
        main()
    except GitHubError as error:
        sys.exit(f"GitHub: {error}\nThe list was not changed")
