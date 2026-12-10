import itertools
import random

import pytest

from pysat.card import EncType
from pysat.examples.fm import FM
from pysat.formula import WCNF, WCNFPlus


def satisfies(model, clauses):
    vals = set(model)
    return all(any(l in vals for l in cl) for cl in clauses)


def falsified_cost(model, soft, wght):
    vals = set(model)
    return sum(w for cl, w in zip(soft, wght) if not any(l in vals for l in cl))


def brute_force_cost(hard, soft, wght, nv, atms=()):
    """
        Optimum MaxSAT cost by enumeration, or None if the hard part is UNSAT.
    """

    best = None
    for bits in itertools.product([False, True], repeat=nv):
        model = [v if bits[v - 1] else -v for v in range(1, nv + 1)]
        if not satisfies(model, hard):
            continue
        if not all(sum(l in model for l in lits) <= k for lits, k in atms):
            continue
        cost = falsified_cost(model, soft, wght)
        if best is None or cost < best:
            best = cost
    return best


def make_wcnf(hard, soft, wght):
    wcnf = WCNF()
    for cl in hard:
        wcnf.append(cl)
    for cl, w in zip(soft, wght):
        wcnf.append(cl, weight=w)
    return wcnf


def random_instance(seed, nv=6, nhard=4, nsoft=8, maxw=5):
    rng = random.Random(seed)

    def clause(maxlen):
        vs = rng.sample(range(1, nv + 1), rng.randint(1, maxlen))
        return [v if rng.random() < 0.5 else -v for v in vs]

    hard = [clause(3) for _ in range(nhard)]
    soft = [clause(2) for _ in range(nsoft)]
    wght = [rng.randint(1, maxw) for _ in range(nsoft)]
    return hard, soft, wght


def check_result(fm, hard, soft, wght, nv, atms=()):
    expected = brute_force_cost(hard, soft, wght, nv, atms)
    assert expected is not None
    assert fm.cost == expected
    assert satisfies(fm.model, hard)
    assert all(abs(l) <= nv for l in fm.model)
    assert falsified_cost(fm.model, soft, wght) == expected
    for lits, k in atms:
        assert sum(l in fm.model for l in lits) <= k


def test_fm_docstring_example():
    hard = [[-1, -2], [-1, -3], [-2, -3]]
    soft = [[1], [2], [3]]
    wcnf = make_wcnf(hard, soft, [1, 1, 1])
    with FM(wcnf, verbose=0) as fm:
        assert fm.compute()
        assert fm.cost == 2
        assert sum(l > 0 for l in fm.model) == 1
        check_result(fm, hard, soft, [1, 1, 1], 3)


def test_fm_unsat_hard_part():
    wcnf = make_wcnf([[1], [-1]], [[2]], [1])
    with FM(wcnf, verbose=0) as fm:
        assert fm.compute() is False


def test_fm_no_soft_clauses():
    wcnf = make_wcnf([[1, 2], [-1]], [], [])
    with FM(wcnf, verbose=0) as fm:
        assert fm.compute()
        assert fm.cost == 0
        assert satisfies(fm.model, [[1, 2], [-1]])


def test_fm_all_soft_satisfiable():
    hard = [[1, 2]]
    soft = [[1], [3], [-2]]
    wght = [2, 3, 4]
    with FM(make_wcnf(hard, soft, wght), verbose=0) as fm:
        assert fm.compute()
        assert fm.cost == 0
        check_result(fm, hard, soft, wght, 3)


def test_fm_unit_core():
    # soft clause [1] conflicts with the hard part on its own
    hard = [[-1]]
    soft = [[1], [2]]
    wght = [7, 1]
    with FM(make_wcnf(hard, soft, wght), verbose=0) as fm:
        assert fm.compute()
        assert fm.cost == 7
        check_result(fm, hard, soft, wght, 2)


def test_fm_weight_splitting():
    # the core {[1], [2]} has weights 5 and 2, so [1] must be split
    hard = [[-1, -2]]
    soft = [[1], [2]]
    wght = [5, 2]
    with FM(make_wcnf(hard, soft, wght), verbose=0) as fm:
        assert fm.compute()
        assert fm.cost == 2
        assert 1 in fm.model and -2 in fm.model


def test_fm_split_clause_in_later_core():
    # a split clause reappears in a later core; its weight there must be
    # the reduced one, otherwise the cost is overestimated (7 instead of 6)
    hard = [[-1, -3], [-1, -4], [-1, -5], [-2, -3], [-3, -4], [-4, -5]]
    soft = [[1], [2], [3], [4], [5]]
    wght = [1, 3, 4, 2, 2]
    with FM(make_wcnf(hard, soft, wght), solver='g3', verbose=0) as fm:
        assert fm.compute()
        assert fm.cost == 6
        check_result(fm, hard, soft, wght, 5)


def test_fm_does_not_modify_input():
    hard, soft, wght = random_instance(3)
    wcnf = make_wcnf(hard, soft, wght)
    before = (wcnf.nv, [cl[:] for cl in wcnf.hard],
              [cl[:] for cl in wcnf.soft], wcnf.wght[:])
    with FM(wcnf, verbose=0) as fm:
        fm.compute()
    assert (wcnf.nv, wcnf.hard, wcnf.soft, wcnf.wght) == before


@pytest.mark.parametrize('enc', [
    EncType.pairwise, EncType.bitwise, EncType.seqcounter,
    EncType.cardnetwrk, EncType.sortnetwrk, EncType.ladder,
    EncType.totalizer, EncType.mtotalizer, EncType.kmtotalizer,
])
@pytest.mark.parametrize('seed', range(3))
def test_fm_random_weighted_vs_brute_force(enc, seed):
    hard, soft, wght = random_instance(seed)
    expected = brute_force_cost(hard, soft, wght, 6)
    with FM(make_wcnf(hard, soft, wght), enc=enc, solver='g3', verbose=0) as fm:
        if expected is None:
            assert fm.compute() is False
        else:
            assert fm.compute()
            check_result(fm, hard, soft, wght, 6)


@pytest.mark.parametrize('solver', ['m22', 'g4', 'cd19'])
def test_fm_solvers_agree(solver):
    hard, soft, wght = random_instance(11, nv=7, nsoft=10)
    with FM(make_wcnf(hard, soft, wght), solver=solver, verbose=0) as fm:
        assert fm.compute()
        check_result(fm, hard, soft, wght, 7)


@pytest.mark.parametrize('solver', ['mc', 'cd195'])
def test_fm_native_encoding_plain_wcnf(solver):
    # native AtMost1 on a formula without AtMost constraints of its own;
    # no soft clause conflicts with the hard part alone, so every core has
    # at least two clauses and is relaxed with a native AtMost1 constraint
    hard = [[-1, -2], [-1, -3], [-2, -3]]
    soft = [[1], [2], [3]]
    wght = [3, 2, 1]
    with FM(make_wcnf(hard, soft, wght), enc=EncType.native,
            solver=solver, verbose=0) as fm:
        assert fm.compute()
        assert fm.cost == 3
        check_result(fm, hard, soft, wght, 3)


@pytest.mark.parametrize('solver', ['mc', 'cd195'])
def test_fm_wcnfplus_with_atmost(solver):
    hard = [[1, 2, 3]]
    atms = [([1, 2, 3], 1)]
    soft = [[1], [2], [3], [-1, 4]]
    wght = [3, 2, 1, 5]
    wcnf = WCNFPlus()
    for cl in hard:
        wcnf.append(cl)
    for lits, k in atms:
        wcnf.append([lits, k], is_atmost=True)
    for cl, w in zip(soft, wght):
        wcnf.append(cl, weight=w)
    with FM(wcnf, enc=EncType.native, solver=solver, verbose=0) as fm:
        assert fm.compute()
        check_result(fm, hard, soft, wght, 4, atms)


def test_fm_atmost_unsupported_solver():
    wcnf = WCNFPlus()
    wcnf.append([1, 2])
    wcnf.append([[1, 2], 1], is_atmost=True)
    wcnf.append([1], weight=1)
    with pytest.raises(AssertionError, match='g3 does not support'):
        FM(wcnf, solver='g3', verbose=0)


def test_fm_verbose_output(capsys):
    hard = [[-1, -2], [-1, -3], [-2, -3]]
    soft = [[1], [2], [3]]
    with FM(make_wcnf(hard, soft, [1, 1, 1]), verbose=2) as fm:
        fm.compute()
    out = capsys.readouterr().out
    assert 'c cost: 1; core sz: 2' in out
    assert 'c cost: 2;' in out


def test_fm_oracle_time():
    with FM(make_wcnf([[-1, -2]], [[1], [2]], [1, 1]), verbose=0) as fm:
        fm.compute()
        assert fm.oracle_time() >= 0.0
