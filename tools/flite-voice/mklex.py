"""Cuts Flite's pronunciation dictionary (the words its spelling rules get
wrong) down to the commonest, by the word frequencies of the US English
language model that comes with pocketsphinx.

  python mklex.py FLITE/lang/cmulex/cmu_lex_data_raw.c FLITE/lang/cmulex/cmu_lex_entries_huff_table.c BYTES OUT.inc
"""
import re, sys
from pocketsphinx import NGramModel, get_model_path

raw, huff, room, out = sys.argv[1], sys.argv[2], int(sys.argv[3]), sys.argv[4]
data = [int(x) for x in re.findall(r"\d+", re.sub(r"/\*.*?\*/", "", open(raw).read(), flags=re.S))]
letters = [""] + [eval(s) for s in re.findall(r'"(?:[^"\\]|\\.)*"', open(huff).read())]
lm = NGramModel.readfile(get_model_path() + "/en-us/en-us.lm.bin")
none = lm.prob(["zxqvzz"])

entries, i = [], 0   # an entry: phones, 255, the word, 0
while i < len(data):
    j = data.index(255, i)
    k = data.index(0, j)
    entries.append((data[i:k + 1], "".join(letters[c] for c in data[j + 1:k])))
    i = k + 1
order = sorted(range(len(entries)), key=lambda n: -lm.prob([entries[n][1][1:]]))   # the first letter is the part of speech
keep, size = set(), 0
for n in order:
    if lm.prob([entries[n][1][1:]]) <= none or size + len(entries[n][0]) > room:
        break
    keep.add(n)
    size += len(entries[n][0])
flat = [b for n in sorted(keep) for b in entries[n][0]]
with open(out, "w") as f:
    for n in range(0, len(flat), 24):
        f.write(",".join(map(str, flat[n:n + 24])) + ",\n")
print(len(entries), "entries,", len(keep), "kept,", size, "bytes; the last one in:", entries[order[len(keep) - 1]][1][1:])
