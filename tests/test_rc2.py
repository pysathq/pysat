import itertools
from itertools import islice
import random
import pytest
from pysat.examples.rc2 import RC2, RC2Stratified
from pysat.formula import WCNF


def brute_force(hard, soft, nv):
    """
        Exhaustively compute the optimal MaxSAT cost of a small formula.
        Returns ``None`` if the hard part is unsatisfiable.
    """

    best = None
    for bits in itertools.product([False, True], repeat=nv):
        val = lambda l: bits[abs(l) - 1] == (l > 0)
        if not all(any(val(l) for l in cl) for cl in hard):
            continue
        cost = sum(w for cl, w in soft if not any(val(l) for l in cl))
        if best is None or cost < best:
            best = cost
    return best


def model_cost(hard, soft, model):
    """
        Check that ``model`` satisfies every hard clause and return the total
        weight of the soft clauses it falsifies.
    """

    assign = set(model)
    assert all(any(l in assign for l in cl) for cl in hard)
    return sum(w for cl, w in soft if not any(l in assign for l in cl))


def make_wcnf(hard, soft):
    wcnf = WCNF()
    for cl in hard:
        wcnf.append(cl)
    for cl, w in soft:
        wcnf.append(cl, weight=w)
    return wcnf


def random_instance(seed, nv=7, nhard=6, nsoft=10, maxw=5):
    rng = random.Random(seed)

    def clause():
        vs = rng.sample(range(1, nv + 1), rng.randint(1, 3))
        return [v if rng.random() < 0.5 else -v for v in vs]

    hard = [clause() for _ in range(nhard)]
    soft = [(clause(), rng.randint(1, maxw)) for _ in range(nsoft)]
    return hard, soft


def test_rc2_docstring_example():
    hard = [[-1, -2], [-1, -3], [-2, -3]]
    soft = [([1], 1), ([2], 1), ([3], 1)]
    with RC2(make_wcnf(hard, soft)) as rc2:
        model = rc2.compute()
        assert rc2.cost == 2
    assert model_cost(hard, soft, model) == 2


@pytest.mark.parametrize('cls', [RC2, RC2Stratified])
@pytest.mark.parametrize('solver', ['g3', 'm22', 'cd19'])
@pytest.mark.parametrize('seed', range(8))
def test_rc2_matches_brute_force(cls, solver, seed):
    hard, soft = random_instance(seed)
    best = brute_force(hard, soft, 7)

    with cls(make_wcnf(hard, soft), solver=solver) as rc2:
        model = rc2.compute()

        if best is None:
            assert model is None
        else:
            assert rc2.cost == best
            assert model_cost(hard, soft, model) == best


@pytest.mark.parametrize('opts', [
    dict(adapt=True), dict(exhaust=True), dict(minz=True),
    dict(incr=True), dict(trim=5),
    dict(adapt=True, exhaust=True, minz=True),
])
@pytest.mark.parametrize('seed', range(5))
def test_rc2_options_keep_optimum(opts, seed):
    hard, soft = random_instance(100 + seed, nhard=3, nsoft=12)
    best = brute_force(hard, soft, 7)

    with RC2(make_wcnf(hard, soft), **opts) as rc2:
        model = rc2.compute()

        if best is None:
            assert model is None
        else:
            assert rc2.cost == best
            assert model_cost(hard, soft, model) == best


def test_rc2_unsatisfiable_hard_part():
    hard = [[1], [-1]]
    soft = [([2], 1)]
    with RC2(make_wcnf(hard, soft)) as rc2:
        assert rc2.compute() is None


def test_rc2_all_soft_satisfiable_cost_zero():
    soft = [([1, 2], 3), ([-1], 2), ([2, 3], 1)]
    with RC2(make_wcnf([], soft)) as rc2:
        model = rc2.compute()
        assert rc2.cost == 0
    assert model_cost([], soft, model) == 0


def test_rc2_enumerate_costs_are_nondecreasing():
    hard = [[1, 2, 3]]
    soft = [([-1], 1), ([-2], 2), ([-3], 3)]
    expected = sorted(model_cost(hard, soft, [v if b else -v for v, b in zip((1, 2, 3), bits)])
            for bits in itertools.product([False, True], repeat=3) if any(bits))

    with RC2(make_wcnf(hard, soft)) as rc2:
        seen, costs = set(), []
        for model in islice(rc2.enumerate(), 20):
            assert tuple(model) not in seen
            seen.add(tuple(model))
            assert model_cost(hard, soft, model) == rc2.cost
            costs.append(rc2.cost)

    # all 7 models satisfying the hard clause, cheapest first
    assert costs == expected


def test_rc2_enumerate_blocks_mcs():
    hard = [[-1, -2], [-2, -3], [-1, -3]]
    soft = [([1], 1), ([2], 1), ([3], 1)]

    with RC2(make_wcnf(hard, soft)) as rc2:
        mcses = []
        for model in islice(rc2.enumerate(block=-1), 20):
            mcses.append(frozenset(v for v in (1, 2, 3) if -v in model))
            assert rc2.cost == 2

    # exactly three MCSes ({2,3}, {1,3}, {1,2}), each found once
    assert len(mcses) == 3 and len(set(mcses)) == 3


def test_rc2_enumerate_blocks_mss():
    hard = [[-1, -2], [-2, -3], [-1, -3]]
    soft = [([1], 1), ([2], 1), ([3], 1)]

    with RC2(make_wcnf(hard, soft)) as rc2:
        sats = [frozenset(v for v in (1, 2, 3) if v in model)
                for model in islice(rc2.enumerate(block=1), 20)]

    # MSS blocking forces a previously satisfied soft clause to be falsified,
    # so no later satisfied set contains an earlier one
    for i, later in enumerate(sats):
        assert not any(earlier <= later for earlier in sats[:i])

    # the three MSSes {1}, {2}, {3} come first
    assert set(sats[:3]) == {frozenset([1]), frozenset([2]), frozenset([3])}


def test_rc2_add_clause_incrementally():
    rc2 = RC2(WCNF())
    for cl in ([-1, -2], [-1, -3], [-2, -3]):
        assert rc2.add_clause(cl) is None
    for v in (1, 2, 3):
        rc2.add_clause([v], weight=v)

    model = rc2.compute()
    assert rc2.cost == 3 and 3 in model

    rc2.delete()


@pytest.mark.parametrize('prefix', [0, 3])
@pytest.mark.parametrize('blo', ['basic', 'div', 'cluster', 'full'])
@pytest.mark.parametrize('nohard', [False, True])
def test_rc2_stratified_incremental_soft_clauses(prefix, blo, nohard):
    hard = [[-1, -2], [-2, 3]]
    soft = [([1], 1), ([1], 4), ([2], 6), ([1], 4), ([-3, 4], 3)]
    formula = make_wcnf(hard if prefix else [], soft[:prefix])
    best = brute_force(hard, soft, 4)

    with RC2Stratified(formula, blo=blo, nohard=nohard) as rc2:
        if not prefix:
            for clause in hard:
                rc2.add_clause(clause)
        for clause, weight in soft[prefix:]:
            rc2.add_clause(clause, weight=weight)

        model = rc2.compute()
        assert rc2.cost == best
        assert model_cost(hard, soft, model) == best


@pytest.mark.parametrize('blo', ['basic', 'div', 'cluster', 'full'])
def test_rc2_stratified_add_after_compute(blo):
    hard = [[-1, -2]]
    soft = [([1], 1), ([2], 2)]

    with RC2Stratified(make_wcnf(hard, soft), blo=blo, nohard=True) as rc2:
        for addition in (None, ([1], 4), ([-2], 3)):
            if addition is not None:
                clause, weight = addition
                rc2.add_clause(clause, weight=weight)
                soft.append(addition)

            model = rc2.compute()
            best = brute_force(hard, soft, 2)
            assert rc2.cost == best
            assert model_cost(hard, soft, model) == best

        hard.append([-1])
        rc2.add_clause([-1])
        model = rc2.compute()
        best = brute_force(hard, soft, 2)
        assert rc2.cost == best
        assert model_cost(hard, soft, model) == best


def test_rc2_delete_is_safe_to_repeat():
    rc2 = RC2(make_wcnf([[1, 2]], [([-1], 1)]))
    assert rc2.compute() is not None
    rc2.delete()
    rc2.delete()
