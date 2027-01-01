"""Asks the helpers hundreds of questions and compares the answers with what
Python says."""
import calendar
import datetime
import pathlib
import random
import subprocess
import sys
import tempfile

ROOT = pathlib.Path(__file__).parent.parent
NOW = datetime.datetime(2027, 1, 1, 21, 30)
SECONDS = calendar.timegm(NOW.timetuple())
random.seed(7)
build = pathlib.Path(tempfile.mkdtemp())


def helper(name):
    out = build / name
    subprocess.run(["clang", "-std=gnu17", "-O1", "-w", "-fno-builtin", "-fno-math-errno", f"-DNOW={SECONDS}u", f'-DHELPER="../programs/{name}/main.c"',
                    str(ROOT / "tests/helpers.c"), str(ROOT / "lib/date.c"), str(ROOT / "lib/text.c"), "-o", str(out)], check=True)

    def ask(questions):
        text = "\n".join(questions).encode("latin-1") + b"\n"
        lines = subprocess.run([out], input=text, capture_output=True, check=True).stdout.decode("latin-1").splitlines()
        return [(int(k), int(when), text) for k, when, text in (line.split(" ", 2) for line in lines)]

    return ask


failed = tried = 0


def compare(question, got, wanted):
    global failed, tried
    tried += 1
    if got != wanted:
        failed += 1
        if failed < 25:
            print(f"  {question!r}: {got!r}, should be {wanted!r}")


# ---- sums
sums = helper("sums")
fixed = {
    "450 + 380 =": "830", "0.1 + 0.2 =": "0.3", "7 * 6 =": "42", "(12 + 5) * 3 =": "51", "18% of 2500 =": "450", "500 + 18% =": "590", "500 - 10% =": "450",
    "10 / 4 =": "2.5", "10 / 3 =": "3.3333333333", "2 ^ 10 =": "1024", "5 / 0 =": "can't divide by 0", "rent 9500 + 700 =": "10,200", "12 x 12 =": "144",
    "12 times 12 =": "144", "9 plus 1 =": "10", "9 minus 12 =": "-3", "1,200 + 300 =": "1,500", "99.50 + 0.50 =": "100.00", "12 + =": "", "12 =": "",
    "hello =": "", "12 + 5": "", "-5 + 3 =": "-2", "2 + 3 * 4 =": "14", "100 divided by 8 =": "12.5", "3.14 * 2 * 2 =": "12.56", "(2 + 3 =": "",
    "milk 62|rice 140.50|total": "202.50", "1 + 1 =|eggs 30|bread 45|total": "75", "apples 3 kg 240|total:": "240", "total": "", "hello|total": "", "12|7|sum": "19",
}
for (q, want), (kind, _, text) in zip(fixed.items(), sums(fixed)):
    compare(q, text, want)
cases = []
for _ in range(600):
    parts, text = random.randint(2, 4), ""
    numbers = [random.choice([str(random.randint(1, 9999)), f"{random.randint(0, 999)}.{random.randint(1, 9)}"]) for _ in range(parts)]
    text = numbers[0]
    for n in numbers[1:]:
        text += f" {random.choice('+-*/')} {n}"
    cases.append(text)
for q, (kind, _, text) in zip(cases, sums([c + " =" for c in cases])):
    want = eval(q)
    got = float(text.replace(",", "")) if text and text[0] in "-0123456789" else None
    compare(q, got is not None and abs(got - want) <= max(1e-9 * abs(want), 6e-10), True)

# ---- bells
bell = helper("bell")


def at(h, m, day=1):
    return calendar.timegm(datetime.datetime(2027, 1, day, h, m).timetuple())


times = {
    "5:30 call Anil": at(5, 30, 2), "5:30 pm call Anil": at(17, 30, 2), "call Anil at 10 pm": at(22, 0), "9:45 medicine": at(21, 45), "9:15 medicine": at(9, 15, 2),
    "tomorrow 7 am school": at(7, 0, 2), "tea in 10 minutes": SECONDS + 600, "in 2 hours cake": SECONDS + 7200, "23:10 train": at(23, 10), "12 am": at(0, 0, 2),
    "12:15 pm lunch": at(12, 15, 2), "call at 6": at(6, 0, 2), "buy 5 apples": 0, "I am 30": 0, "25:70": 0, "13 pm": 0, "total 530": 0,
}
for (q, want), (kind, when, _) in zip(times.items(), bell(times)):
    compare(q, when if kind == 2 else 0, want)

# ---- calendar
days = helper("calendar")
cases, wanted = [], []
for _ in range(500):
    d = datetime.date(2027, 1, 1) + datetime.timedelta(days=random.randint(-365, 20000))
    form = random.choice([f"{d.day} {calendar.month_name[d.month]} {d.year}", f"{calendar.month_abbr[d.month]} {d.day}, {d.year}", f"{d.day}/{d.month}/{d.year}", f"{d.day}th of {calendar.month_name[d.month].lower()} {d.year}"])
    ahead = (d - NOW.date()).days
    cases.append(form)
    wanted.append(f"{calendar.day_name[d.weekday()]}, " + ("that's today" if not ahead else "tomorrow" if ahead == 1 else f"in {ahead} days" if ahead > 0 else f"{-ahead} days ago"))
for q, want, (kind, _, text) in zip(cases, wanted, days(cases)):
    compare(q, text, want)
for q, want in {"calendar": "Draw the calendar of January 2027", "march 2027": "Draw the calendar of March 2027", "february": "Draw the calendar of February 2027",
                "31 february 2027": "", "may I come in": "", "32 march": "", "today": "is Friday, 1 January", "5 may": "Wednesday, in 124 days"}.items():
    compare(q, days([q])[0][2], want)

print(f"{tried} questions, {failed} wrong answers")
sys.exit(failed > 0)
