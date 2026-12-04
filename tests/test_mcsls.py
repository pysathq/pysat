import itertools
from itertools import islice
import random
import pytest
from pysat.examples.mcsls import MCSls
from pysat.formula import WCNF, WCNFPlus


def falsified_sets(hard, soft, nv, atms=()):
    """
        Exhaustively collect, for every assignment satisfying the hard part,
        the set of (1-based) soft clause ids it falsifies.
    """

    res = set()
    for bits in itertools.product([False, True], repeat=nv):
        val = lambda l: bits[abs(l) - 1] == (l > 0)
        if not all(any(val(l) for l in cl) for cl in hard):
            continue
        if not all(sum(val(l) for l in lits) <= k for lits, k in atms):
            continue
        res.add(frozenset(i for i, cl in enumerate(soft, 1)
                          if not any(val(l) for l in cl)))
    return res


def all_mcses(hard, soft, nv, atms=()):
    """
        All minimal correction subsets: inclusion-minimal falsified sets.
    """

    fs = falsified_sets(hard, soft, nv, atms)
    return {s for s in fs if not any(t < s for t in fs)}


def make_wcnf(hard, soft):
    wcnf = WCNF()
    for cl in hard:
        wcnf.append(cl)
    for cl in soft:
        wcnf.append(cl, weight=1)
    return wcnf


def random_instance(seed, nv=6, nhard=5, nsoft=8):
    rng = random.Random(seed)

    def clause(maxlen):
        vs = rng.sample(range(1, nv + 1), rng.randint(1, maxlen))
        return [v if rng.random() < 0.5 else -v for v in vs]

    hard = [clause(3) for _ in range(nhard)]
    soft = [clause(2) for _ in range(nsoft)]
    return hard, soft


def test_mcsls_docstring_example():
    hard = [[-1, -2], [-1, -3], [-2, -3]]
    soft = [[1], [2], [3]]
    with MCSls(make_wcnf(hard, soft), use_cld=True, solver_name='g3') as mcsls:
        mcses = []
        for mcs in mcsls.enumerate():
            mcsls.block(mcs)
            mcses.append(mcs)

    assert sorted(map(sorted, mcses)) == [[1, 2], [1, 3], [2, 3]]


@pytest.mark.parametrize('use_cld', [False, True])
@pytest.mark.parametrize('solver', ['g3', 'm22', 'cd19'])
@pytest.mark.parametrize('seed', range(10))
def test_mcsls_compute_returns_an_mcs(use_cld, solver, seed):
    hard, soft = random_instance(seed)
    expected = all_mcses(hard, soft, 6)

    with MCSls(make_wcnf(hard, soft), use_cld=use_cld, solver_name=solver) as mcsls:
        mcs = mcsls.compute()

    if not falsified_sets(hard, soft, 6):
        assert mcs is None
    else:
        assert frozenset(mcs) in expected


@pytest.mark.parametrize('use_cld', [False, True])
@pytest.mark.parametrize('solver', ['g3', 'm22', 'cd19'])
@pytest.mark.parametrize('seed', range(10))
def test_mcsls_enumerate_finds_every_mcs_once(use_cld, solver, seed):
    hard, soft = random_instance(seed)
    expected = all_mcses(hard, soft, 6)

    with MCSls(make_wcnf(hard, soft), use_cld=use_cld, solver_name=solver) as mcsls:
        found = []
        for mcs in mcsls.enumerate():
            found.append(frozenset(mcs))
            mcsls.block(mcs)

    assert len(found) == len(set(found))
    assert set(found) == expected


def test_mcsls_unsatisfiable_hard_part():
    hard = [[1], [-1]]
    soft = [[2], [-2]]
    with MCSls(make_wcnf(hard, soft)) as mcsls:
        assert mcsls.compute() is None
        assert list(mcsls.enumerate()) == []


def test_mcsls_all_soft_satisfiable_gives_empty_mcs():
    soft = [[1, 2], [-1], [2, 3]]
    with MCSls(make_wcnf([], soft)) as mcsls:
        assert mcsls.compute() == []
        # the only MCS is the empty set: blocking it exhausts the formula
        mcsls.block([])
        assert mcsls.compute() is None


def test_mcsls_enumerate_does_not_block_by_itself():
    hard = [[-1, -2]]
    soft = [[1], [2]]
    with MCSls(make_wcnf(hard, soft)) as mcsls:
        first = list(islice(mcsls.enumerate(), 5))

    # without block() the enumeration never terminates; it keeps
    # yielding MCSes (all of them valid) instead of exhausting
    assert len(first) == 5
    assert all(frozenset(m) in all_mcses(hard, soft, 2) for m in first)


@pytest.mark.parametrize('use_cld', [False, True])
def test_mcsls_enable_prefers_given_soft_clauses(use_cld):
    hard = [[-1, -2], [-1, -3], [-2, -3]]
    soft = [[1], [2], [3]]
    with MCSls(make_wcnf(hard, soft), use_cld=use_cld) as mcsls:
        for keep in (1, 2, 3):
            mcs = mcsls.compute(enable=[keep])
            assert keep not in mcs
            assert frozenset(mcs) in all_mcses(hard, soft, 3)

        # two mutually exclusive soft clauses cannot both be enabled
        assert mcsls.compute(enable=[1, 2]) is None


def test_mcsls_soft_clause_kinds():
    # positive unit, negative unit and multi-literal soft clauses
    # (the last two get fresh selector variables)
    hard = [[1, 2], [-1, -2]]
    soft = [[1], [-2], [-1, -2], [1, 2, 3], [3]]
    expected = all_mcses(hard, soft, 3)

    with MCSls(make_wcnf(hard, soft)) as mcsls:
        found = set()
        for mcs in mcsls.enumerate():
            found.add(frozenset(mcs))
            mcsls.block(mcs)

    assert found == expected


def test_mcsls_add_clause_incrementally():
    hard = [[-1, -2], [-1, -3]]
    soft = [[1], [2]]

    with MCSls(make_wcnf(hard, soft)) as mcsls:
        assert frozenset(mcsls.compute()) in all_mcses(hard, soft, 3)

        # new hard clause forces 3 true, which forbids 1
        mcsls.add_clause([3])
        mcs = mcsls.compute()
        assert 1 in mcs

        # new soft clause is a new clause id (3)
        mcsls.add_clause([-3], soft=True)
        mcses = set()
        for m in mcsls.enumerate():
            mcses.add(frozenset(m))
            mcsls.block(m)

    full_hard = hard + [[3]]
    full_soft = soft + [[-3]]
    assert mcses == all_mcses(full_hard, full_soft, 3)


def test_mcsls_add_clause_with_fresh_variables():
    # variable 9 is not used by the initial formula; it must not clash
    # with the selector variables created for the soft clauses
    soft = [[1, 2], [-1], [-2]]
    hard = [[1, 2]]

    with MCSls(make_wcnf(hard, soft)) as mcsls:
        mcsls.add_clause([9, -1])
        mcsls.add_clause([-9], soft=False)
        mcses = set()
        for m in mcsls.enumerate():
            mcses.add(frozenset(m))
            mcsls.block(m)

    assert mcses == all_mcses(hard + [[-1]], soft, 2)


@pytest.mark.parametrize('rounds', [1, 2])
@pytest.mark.parametrize('seed', range(5))
def test_mcsls_with_preprocessing(rounds, seed):
    hard, soft = random_instance(50 + seed)
    expected = all_mcses(hard, soft, 6)

    with MCSls(make_wcnf(hard, soft), process=rounds) as mcsls:
        found = set()
        for mcs in mcsls.enumerate():
            found.add(frozenset(mcs))
            mcsls.block(mcs)

    assert found == expected


def test_mcsls_native_atmost_constraint():
    wcnf = WCNFPlus()
    wcnf.append([[1, 2, 3], 1], is_atmost=True)
    for v in (1, 2, 3):
        wcnf.append([v], weight=1)

    expected = all_mcses([], [[1], [2], [3]], 3, atms=[([1, 2, 3], 1)])

    with MCSls(wcnf, solver_name='mc') as mcsls:
        found = set()
        for mcs in mcsls.enumerate():
            found.add(frozenset(mcs))
            mcsls.block(mcs)

    assert found == expected == {frozenset({1, 2}), frozenset({1, 3}), frozenset({2, 3})}


def test_mcsls_native_atmost_needs_a_capable_solver():
    wcnf = WCNFPlus()
    wcnf.append([[1, 2], 1], is_atmost=True)
    wcnf.append([1], weight=1)

    with pytest.raises(AssertionError):
        MCSls(wcnf, solver_name='g3')


def test_mcsls_delete_is_safe_to_repeat():
    mcsls = MCSls(make_wcnf([[1, 2]], [[-1]]))
    assert mcsls.compute() is not None
    mcsls.delete()
    mcsls.delete()


def test_mcsls_duplicate_unit_soft_clauses():
    # identical positive unit soft clauses are distinct soft clauses
    # (ids 1 and 2), so the MCS {1, 2} must be reported with both ids
    hard = [[-1, -2]]
    soft = [[1], [1], [2]]

    with MCSls(make_wcnf(hard, soft)) as mcsls:
        found = []
        for mcs in mcsls.enumerate():
            found.append(frozenset(mcs))
            mcsls.block(mcs)

    assert set(found) == all_mcses(hard, soft, 2) == {frozenset({3}), frozenset({1, 2})}
    assert len(found) == 2


def test_mcsls_duplicate_unit_soft_clause_added_incrementally():
    hard = [[-1, -2]]
    soft = [[1], [2]]

    with MCSls(make_wcnf(hard, soft)) as mcsls:
        mcsls.add_clause([1], soft=True)
        found = set()
        for mcs in mcsls.enumerate():
            found.add(frozenset(mcs))
            mcsls.block(mcs)

    assert found == all_mcses(hard, soft + [[1]], 2)
