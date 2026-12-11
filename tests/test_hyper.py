import itertools
import random
import pytest
from pysat.examples.hyper import Hyper
from pysat.formula import WCNF


def problem(theory, hypos, weights=None, nv=0):
    wcnf = WCNF()
    wcnf.extend(theory)
    wcnf.extend(hypos, weights=weights if weights else [1] * len(hypos))
    wcnf.nv = max(wcnf.nv, nv)
    return wcnf


def minimal_explanations(nv, theory, hypos, manifest):
    """
        Subset-minimal explanations by enumeration over all the assignments.
    """

    asg = list(itertools.product([False, True], repeat=nv))
    holds = lambda cl, b: any(b[abs(l) - 1] == (l > 0) for l in cl)

    expls = []
    for k in range(len(hypos) + 1):
        for sub in itertools.combinations(range(len(hypos)), k):
            models = [b for b in asg if all(holds(cl, b) for cl in theory + [hypos[i] for i in sub])]
            if models and all(holds([m], b) for b in models for m in manifest):
                expls.append(frozenset(i + 1 for i in sub))

    return {e for e in expls if not any(f < e for f in expls)}


def test_paper_example():
    # example 1 of the ECAI 2016 paper: the explanations are {x1} and {x2, x3}
    wcnf = problem([[-1, 4], [-2, -3, 4]], [[1], [2], [3]])

    with Hyper(wcnf, [4]) as hyper:
        assert hyper.compute() == [1] and hyper.cost == 1
        assert list(hyper.enumerate()) == [[2, 3]] and hyper.cost == 2


@pytest.mark.parametrize('theory, expected', [
    ([[4]], [[]]),          # the theory alone entails the manifestation
    ([[4], [-4]], []),      # the theory is inconsistent
    ([[-1, 2]], []),        # no set of hypotheses entails the manifestation
])
def test_trivial_cases(theory, expected):
    with Hyper(problem(theory, [[1], [2], [3]], nv=4), [4]) as hyper:
        assert list(hyper.enumerate()) == expected


@pytest.mark.parametrize('opts', [
    dict(), dict(reduce=1), dict(bootstrap=-1, reduce=0.5),
    dict(bootstrap=2, nodisj=True, solver='cd19'),
    dict(unsorted=True, dcalls=True), dict(unsorted=True, puresat='mgh', reduce=1),
])
@pytest.mark.parametrize('seed', [0, 2, 7, 27, 41, 49])  # 2-3 explanations, but none for 2
def test_matches_brute_force(opts, seed):
    rng = random.Random(seed)

    # rules deriving manifestations 6 and 7 from the hypotheses over 1..5
    theory = [[-rng.choice([-1, 1]) * h for h in rng.sample(range(1, 6), rng.randint(1, 3))] + [m]
              for m in (6, 7) for _ in range(rng.randint(1, 3))]
    theory += [[rng.choice([-1, 1]) * v for v in rng.sample(range(1, 8), 2)] for _ in range(2)]
    hypos = [[rng.choice([-1, 1]) * h] for h in range(1, 6)]
    weights = [rng.randint(1, 5) for _ in hypos]
    manifest = [6, 7][:rng.randint(1, 2)]

    expected = minimal_explanations(7, theory, hypos, manifest)
    cost = lambda e: sum(weights[i - 1] for i in e)

    with Hyper(problem(theory, hypos, weights, nv=7), manifest, **opts) as hyper:
        got = []
        for expl in hyper.enumerate():
            assert hyper.cost == cost(expl)
            got.append(expl)

    assert set(map(frozenset, got)) == expected and len(got) == len(expected)
    if not opts.get('unsorted'):
        assert [cost(e) for e in got] == sorted(cost(e) for e in got)
