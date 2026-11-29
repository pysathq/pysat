import math
import pytest
from pysat.card import ITotalizer
from pysat.formula import IDPool
from pysat.solvers import Solver


def count_projected(clauses, lits, assumption, solver_name):
    """
        Count models of ``clauses`` + unit ``assumption``, projected onto
        the input literals ``lits`` (auxiliary variables are free).
    """

    count = 0
    with Solver(name=solver_name, bootstrap_with=clauses) as solver:
        solver.add_clause([assumption])
        while solver.solve():
            model = set(solver.get_model())
            count += 1
            solver.add_clause([-l if l in model else l for l in lits])
    return count


def expected(n, k):
    """
        Number of assignments to n variables with at most k of them true.
    """

    return sum(math.comb(n, i) for i in range(min(k, n) + 1))


@pytest.mark.parametrize('solver_name', ['m22', 'g4'])
@pytest.mark.parametrize('n', [3, 4, 5, 6])
def test_itot_atmostk(solver_name, n):
    lits = list(range(1, n + 1))
    with ITotalizer(lits=lits, ubound=n - 1) as t:
        assert len(t.rhs) == n, 'rhs should have ubound + 1 entries'
        for k in range(n):
            got = count_projected(t.cnf.clauses, lits, -t.rhs[k], solver_name)
            assert got == expected(n, k), 'wrong count for AtMost-{0}-of-{1}'.format(k, n)


def test_itot_rhs_disjoint_from_inputs():
    lits = [1, 2, 3, 4]
    with ITotalizer(lits=lits, ubound=3) as t:
        assert not set(t.rhs) & set(lits)
        assert all(v > max(lits) for v in t.rhs)
        assert t.top_id >= max(t.rhs)
        assert t.cnf.nv == t.top_id


def test_itot_respects_top_id():
    with ITotalizer(lits=[1, 2, 3], ubound=2, top_id=100) as t:
        aux = set(abs(l) for cl in t.cnf.clauses for l in cl) - {1, 2, 3}
        assert aux and min(aux) > 100, 'auxiliary variables must exceed top_id'


def test_itot_increase():
    lits = list(range(1, 6))
    with ITotalizer(lits=lits, ubound=1) as t:
        before = len(t.cnf.clauses)
        t.increase(ubound=3)
        assert len(t.rhs) == 4
        assert t.nof_new == len(t.cnf.clauses) - before
        assert t.nof_new > 0
        for k in range(4):
            assert count_projected(t.cnf.clauses, lits, -t.rhs[k], 'm22') == expected(5, k)

        # increasing to a smaller or equal bound adds nothing
        size = len(t.cnf.clauses)
        t.increase(ubound=2)
        assert t.nof_new == 0 and len(t.cnf.clauses) == size


def test_itot_extend():
    with ITotalizer(lits=[1, 2, 3], ubound=1) as t:
        # new inputs must not reuse the totalizer's auxiliary variables
        new = [t.top_id + 1, t.top_id + 2]
        t.extend(lits=new, ubound=2)
        lits = [1, 2, 3] + new
        assert sorted(t.lits) == lits
        assert len(t.rhs) == 3
        for k in range(3):
            assert count_projected(t.cnf.clauses, lits, -t.rhs[k], 'm22') == expected(5, k)


def test_itot_extend_with_existing_lits_only_increases():
    with ITotalizer(lits=[1, 2, 3], ubound=1) as t:
        t.extend(lits=[1, 2], ubound=2)
        assert sorted(t.lits) == [1, 2, 3]
        assert len(t.rhs) == 3


def test_itot_merge_with():
    t1 = ITotalizer(lits=[1, 2, 3], ubound=1)
    # the second tree's inputs must lie above the first tree's auxiliaries
    other = list(range(t1.top_id + 1, t1.top_id + 4))
    t2 = ITotalizer(lits=other, ubound=1)
    t1.merge_with(t2, ubound=2)
    lits = [1, 2, 3] + other
    assert sorted(t1.lits) == lits
    assert len(t1.rhs) == 3
    for k in range(3):
        assert count_projected(t1.cnf.clauses, lits, -t1.rhs[k], 'm22') == expected(6, k)
    t2.delete()
    t1.delete()


def test_itot_with_idpool_workaround():
    # ITotalizer takes top_id, not an IDPool (issue #173); the workaround is
    # to start from vpool.top and mark the totalizer's variables as occupied.
    vpool = IDPool()
    lits = [vpool.id('x{0}'.format(i)) for i in range(4)]
    with ITotalizer(lits=lits, ubound=2, top_id=vpool.top) as t:
        vpool.occupy(vpool.top + 1, t.top_id)
        fresh = vpool.id('y')
        used = set(abs(l) for cl in t.cnf.clauses for l in cl)
        assert fresh not in used and fresh > t.top_id


def test_itot_delete_clears_state():
    t = ITotalizer(lits=[1, 2, 3], ubound=2)
    t.delete()
    assert t.cnf.clauses == [] and t.rhs == [] and t.lits == []
    assert t.ubound == 0 and t.top_id == 0 and t.nof_new == 0
    t.delete()  # deleting twice must be safe
