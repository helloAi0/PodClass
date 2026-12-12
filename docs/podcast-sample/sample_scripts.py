"""Hand-written podcast scripts of a chosen length, for measuring the speech engine.

These are NOT written by a language model: they are built from a fixed bank of plain sentences about
batteries. They exist so that episode length and voices can be measured without any API key.
Every turn is unique (the validator refuses repeated turns), speakers alternate, and the presenter
opens and closes. Plain spoken sentences only: no digits, links, formulas or brackets.
"""
from __future__ import annotations

FACTS = [
    "A battery stores energy in chemicals and releases it as an electric current when you need it.",
    "Inside a simple battery there are two different metals, and a liquid or paste sits between them.",
    "One of the metals gives up electrons more easily than the other, and that difference is what pushes the current along.",
    "The side that gives up electrons is called the negative end, and the other side is the positive end.",
    "When you connect a wire between the two ends, the electrons travel through the wire instead of through the liquid.",
    "The liquid in the middle is called the electrolyte, and it lets charged particles move without letting electrons through.",
    "A lemon can work as a very weak battery, because its juice is acidic enough to act as an electrolyte.",
    "The first battery was built over two hundred years ago from discs of zinc and copper separated by wet cloth.",
    "A single cell of a common torch battery gives about one and a half volts of push to the electrons.",
    "Joining cells one after the other adds their voltages together, which is why some batteries are made of several cells.",
    "Voltage tells you how hard the electrons are pushed, and current tells you how many of them flow each second.",
    "A bigger battery does not always push harder, but it usually keeps pushing for longer.",
    "A rechargeable battery can run its chemical reaction backwards when you force a current into it.",
    "Charging reverses the flow, so the chemicals are slowly put back into their original state.",
    "Every time you charge and drain a rechargeable battery, a tiny amount of its ability to store energy is lost.",
    "Heat is the enemy of most batteries, because it speeds up the unwanted reactions that wear them out.",
    "Very cold weather makes a battery sluggish, because the chemical reaction inside slows right down.",
    "A flat battery is not empty of chemicals, it has simply used up the difference that drove the current.",
    "Lithium is very light and gives up its electrons easily, which is why phones and laptops use lithium batteries.",
    "Lead acid batteries are heavy, but they are cheap and can deliver a big burst of current to start a car engine.",
    "The capacity of a battery is often given in amp hours, which says how long it can supply a steady current.",
    "A battery that supplies one amp for ten hours has a capacity of ten amp hours.",
    "Resistance in a circuit limits the current, so a larger resistance means fewer electrons flow for the same push.",
    "If you connect the two ends of a battery directly with a thick wire, a very large current flows and the wire gets hot.",
    "That is called a short circuit, and it can damage the battery or even start a fire.",
    "A switch simply opens or closes the path, so the electrons can only flow while the path is complete.",
    "A circuit needs a complete loop, because electrons cannot pile up in one place and must have a way back to the battery.",
    "Batteries make direct current, which always flows the same way, unlike the mains supply at home.",
    "Solar panels do not store energy, so they are often paired with batteries to save the sunshine for the evening.",
    "Electric cars use large packs of many small cells, wired together to reach the voltage and capacity they need.",
    "Recycling old batteries recovers valuable metals and keeps harmful chemicals out of the soil.",
    "A fuel cell looks like a battery, but it is fed with fuel from outside, so it keeps working as long as the fuel lasts.",
    "Engineers measure how much energy a battery holds for its weight, because lighter batteries make lighter devices.",
    "A dry cell uses a paste instead of a free liquid, which makes it safe to carry around in a pocket.",
    "The little plus and minus signs on a battery tell you which way it must face in your device.",
    "Putting a battery in backwards can stop a device from working, and with some batteries it can cause damage.",
    "Old and new batteries should never be mixed in one device, because the weaker cell gets pushed backwards by the stronger ones.",
    "A voltmeter measures the push between two points, and you connect it across the battery, not in the path of the current.",
    "An ammeter measures the flow, so it has to be placed in the path of the current, like a gate the electrons walk through.",
    "A battery slowly loses charge even when it is switched off, a little like a bucket with a tiny leak.",
    "Researchers are working on solid batteries that replace the liquid with a solid material to make them safer and longer lasting.",
]

QUESTIONS = [
    "So what is actually happening inside the battery?",
    "Why does the battery need two different metals?",
    "And where does the energy come from in the first place?",
    "Is that the same thing as voltage, or is it something else?",
    "What happens when the battery runs flat?",
    "Why do batteries get weaker when they get old?",
    "Can you make a battery at home, just to see it work?",
    "Why does it matter which way the battery faces?",
    "How is a rechargeable battery different from the ordinary kind?",
    "Does a bigger battery always mean more power?",
    "What would happen if I joined the two ends with a wire?",
    "Why do phones use different batteries from cars?",
    "How long will a battery last in a device?",
    "Is it really dangerous to leave a battery in the heat?",
    "So what does the electrolyte do, exactly?",
    "How do people measure what is going on in a circuit?",
    "Why do we need a complete loop for the current to flow?",
    "And what about solar power, where do batteries fit in?",
]

BRIDGES = [
    "That is a good place to pause and pull the pieces together before we go on.",
    "Let us take that one step further, because the next idea builds on it.",
    "Here is a simple way to picture it, and then we will look at a real example.",
    "That brings us to something many listeners get wrong, so let us slow down for a moment.",
    "Before we move on, it helps to keep one thing clear in mind.",
    "Let us look at the same idea from a different angle.",
    "Now we can connect this back to what we said earlier.",
    "This is the point where the everyday examples really help.",
]

OPENING = "Welcome to the show. Today we are talking about batteries, what is inside them, and how they push electrons around a circuit."
CLOSING = "That is all for today. A battery turns stored chemical energy into a flow of electrons, and a complete loop lets that flow reach your device. Thanks for listening."


def words(text: str) -> int:
    return len(text.split())


def _fact_pair(n: int) -> str:
    a = n % len(FACTS)
    b = (n * 7 + 3) % len(FACTS)
    if b == a:
        b = (b + 1) % len(FACTS)
    return FACTS[a] + " " + FACTS[b]


def build_script(target_words: int, hosts: int, title: str = "How a battery works") -> dict:
    """A valid script of about `target_words` words, for 2 or 3 hosts."""
    turns = [("presenter", OPENING)]
    used = words(OPENING) + words(CLOSING)
    n = 0
    q = 0
    b = 0
    while used < target_words:
        answer = _fact_pair(n)
        n += 1
        if hosts == 3:
            question = QUESTIONS[q % len(QUESTIONS)]
            if q >= len(QUESTIONS):
                question = question[:-1] + f", part {q // len(QUESTIONS) + 1}?"
            q += 1
            turns.append(("student", question))
            turns.append(("expert", answer))
            used += words(question) + words(answer)
            # now and then the presenter steers the conversation, so everyone speaks more than once
            if n % 3 == 0 and used < target_words:
                bridge = BRIDGES[b % len(BRIDGES)]
                if b >= len(BRIDGES):
                    bridge = bridge[:-1] + f", round {b // len(BRIDGES) + 1}."
                b += 1
                turns.append(("presenter", bridge))
                used += words(bridge)
        else:  # two hosts: the expert answers, the presenter asks the next question
            turns.append(("expert", answer))
            used += words(answer)
            if used < target_words:
                question = QUESTIONS[q % len(QUESTIONS)]
                if q >= len(QUESTIONS):
                    question = question[:-1] + f", part {q // len(QUESTIONS) + 1}?"
                q += 1
                turns.append(("presenter", question))
                used += words(question)
    if turns[-1][0] == "presenter":  # the presenter closes, so never two presenter turns in a row
        turns.pop()
    turns.append(("presenter", CLOSING))
    return {"title": title, "language": "en", "turns": [{"speaker": s, "text": t} for s, t in turns]}


def total_words(script: dict) -> int:
    return sum(words(t["text"]) for t in script["turns"])


if __name__ == "__main__":
    import json
    import sys

    target = int(sys.argv[1]) if len(sys.argv) > 1 else 180
    hosts = int(sys.argv[2]) if len(sys.argv) > 2 else 3
    s = build_script(target, hosts)
    print(json.dumps({"words": total_words(s), "turns": len(s["turns"])}))
