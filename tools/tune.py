#!/usr/bin/env python3
"""Parameter tuning for Fonetik.

evaluate(): runs build/fonetik on a "misspelled expected" list and reports the rank of the
expected word. search(): coordinate search over parameters.ini values, scored on the dev set.
usage: tools/tune.py eval [pairs]      tools/tune.py search
"""
import itertools, json, os, re, subprocess, sys

ROOT = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..')
HOME = os.path.join(ROOT, 'data')
INI = os.path.join(HOME, 'ini', 'parameters.ini')

def read_ini():
    sections, cur = {}, None
    for line in open(INI):
        line = line.strip()
        if line.startswith('['): cur = line[1:-1]; sections[cur] = {}
        elif '=' in line: k, v = line.split('=', 1); sections[cur][k.strip()] = v.strip()
    return sections

def write_ini(s):
    with open(INI, 'w') as f:
        for sec, kv in s.items():
            f.write(f'[{sec}]\n' + ''.join(f'{k} = {v}\n' for k, v in kv.items()) + '\n')

def load_pairs(path):
    return [l.split() for l in open(path) if l.strip()]

def evaluate(pairs, top=100, verbose=False):
    words = sorted({p[0] for p in pairs})
    jobs = os.cpu_count() or 4                       # run the engine in parallel on slices of the words
    procs = [subprocess.Popen([os.path.join(ROOT, 'build', 'fonetik'), '--home', HOME, '--top', str(top)] + words[i::jobs],
                              stdout=subprocess.PIPE, stderr=subprocess.DEVNULL, text=True)
             for i in range(jobs) if words[i::jobs]]
    out = '\n'.join(p.communicate(timeout=600)[0] for p in procs)
    ranks = []
    lines = {l.split(':')[0]: l for l in out.splitlines() if ':' in l}
    for miss, exp in pairs:
        cands = re.findall(r' (\w+)\(', lines.get(miss, ''))
        r = cands.index(exp) if exp in cands else None
        ranks.append(r)
        if verbose: print(f'{miss:14} {exp:14} {"-" if r is None else r+1:>3}  {" ".join(cands[:5])}')
    n = len(pairs)
    m = {'top1': sum(r == 0 for r in ranks) / n, 'top5': sum(r is not None and r < 5 for r in ranks) / n,
         'top10': sum(r is not None and r < 10 for r in ranks) / n, 'found': sum(r is not None for r in ranks) / n,
         'mrr': sum(1 / (r + 1) for r in ranks if r is not None) / n}
    return m

def score(m): return m['mrr'] + 0.25 * m['top5']   # objective: rank 1 matters most, top-5 next

GRID = {
 ('DictionaryIndexConstants', 'AdjustedFreqWeight'): [20, 35, 50, 70, 100],
 ('DictionaryIndexConstants', 'RelativeMinSim'): [0.3, 0.4, 0.5, 0.6, 0.7],
 ('AlgorithmsConstants', 'MinSim'): [1, 2, 3, 5, 8, 12],
 ('AlgorithmsConstants', 'SpellingsSuggestionsListSize'): [10, 20, 30],
 ('LettersMappingRulesConstants', 'MinSim'): [5, 20, 40],
 ('AlgorithmsConstants', 'max_length_diff'): [2, 3, 4, 5],
 ('AlgorithmsConstants', 'min_sim_ratio'): [0.3, 0.5, 0.7],
 ('DictionaryIndexConstants', 'PrevCalcWeight'): [0.2, 0.5, 0.8, 1.0],
 ('DictionaryIndexConstants', 'LinearWeight'): [0, 0.4, 0.8, 1.2],
 ('DictionaryIndexConstants', 'SyntacticWeight'): [0, 0.4, 0.8, 1.2],
 ('DictionaryIndexConstants', 'SameSizeWeight'): [0, 0.03, 0.1],
 ('DictionaryIndexConstants', 'DiffSizeWeight'): [0, 0.02, 0.05, 0.1, 0.2],
 ('DictionaryIndexConstants', 'SameFirstLetter'): [0, 0.03, 0.1, 0.2],
 ('DictionaryIndexConstants', 'SameLastLetter'): [0, 0.03, 0.1],
 ('DictionaryIndexConstants', 'DiffLastLetter'): [0, 0.05, 0.1, 0.2],
 ('DictionaryIndexConstants', 'DictFreqWeight'): [0, 1, 2, 3, 5, 8, 12, 20],
 ('DictionaryIndexConstants', 'filter_out_length_factor'): [3, 10, 30],
 ('SyntacticSimilarityConstants', 'full_size_bonus'): [1, 2, 3],
 ('SyntacticSimilarityConstants', 'first_part_bonus'): [0.5, 1, 1.5, 2],
 ('SyntacticSimilarityConstants', 'middle_part_bonus'): [0.5, 1, 1.5],
 ('SyntacticSimilarityConstants', 'ending_bonus'): [0.5, 1.2, 2],
 ('SyntacticSimilarityConstants', 'letterset_difference_coeff'): [0.3, 0.6, 1.0],
 ('SyntacticSimilarityConstants', 'same_letterset_bonus'): [0, 0.2, 0.5, 1],
 ('SyntacticSimilarityConstants', 'shift_max'): [2, 3, 4],
 ('SyntacticSimilarityConstants', 'length_difference_coeff'): [2, 3, 4],
 ('SyntacticSimilarityConstants', 'doubles_full_match_bonus'): [0.5, 1, 2],
 ('SyntacticSimilarityConstants', 'transposition_bonus'): [4, 8, 12],
 ('DictionaryIndexConstants', 'SamePreLastLetter'): [0, 0.01, 0.05],
 ('DictionaryIndexConstants', 'DiffPreLastLetter'): [0, 0.01, 0.05],
 ('DictionaryIndexConstants', 'OpinionMatters'): [0.8, 50, 100],
 ('DictionaryIndexConstants', 'LinearLimit'): [30, 50, 70],
 ('DictionaryIndexConstants', 'SyntLimit'): [30, 50, 70],
 ('LettersMappingRulesConstants', 'existing_word_bonus'): [20, 60, 100],
 ('LettersMappingRulesConstants', 'recursiondepth'): [1, 2, 3],
 ('NGramConstants', 'NGramStarMargin'): [0.01, 0.02, 0.05, 0.1, 0.2],
}

def search(pairs, rounds=4):
    s = read_ini(); best_m = evaluate(pairs); best = score(best_m)
    print('start', json.dumps(best_m)); sys.stdout.flush()
    for rnd in range(rounds):
        changed = False
        for (sec, key), values in GRID.items():
            orig = s[sec].get(key)
            for v in values:
                if str(v) == orig: continue
                s[sec][key] = str(v); write_ini(s)
                m = evaluate(pairs); sc = score(m)
                if sc > best + 1e-9:
                    best, best_m, orig, changed = sc, m, str(v), True
                    print(f'round {rnd+1}: {key} = {v}  ->', json.dumps({k: round(x, 3) for k, x in best_m.items()})); sys.stdout.flush()
            s[sec][key] = orig; write_ini(s)
        if not changed: break
    return best_m

if __name__ == '__main__':
    cmd = sys.argv[1] if len(sys.argv) > 1 else 'eval'
    if cmd == 'eval':
        pairs = load_pairs(sys.argv[2] if len(sys.argv) > 2 else os.path.join(HOME, 'tests', 'dev_pairs.txt'))
        print(json.dumps({k: round(v, 3) for k, v in evaluate(pairs, verbose='-v' in sys.argv).items()}))
    elif cmd == 'search':
        print('final', json.dumps(search(load_pairs(sys.argv[2] if len(sys.argv) > 2 else os.path.join(HOME, 'tests', 'norvig1_pairs.txt')))))
