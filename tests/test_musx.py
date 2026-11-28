import random
import pytest
from pysat.examples.genhard import PHP
from pysat.examples.musx import MUSX
from pysat.formula import CNF, WCNF
from pysat.solvers import Solver


def is_mus(hard, soft, mus):
    """
        Check that ``mus`` (1-based soft clause indices) is unsatisfiable
        together with ``hard`` and that dropping any single clause makes it
        satisfiable.
    """

    def sat(ids):
        with Solver(bootstrap_with=hard + [soft[i - 1] for i in ids]) as s:
            return s.solve()

    if sat(mus):
        return False
    return all(sat([j for j in mus if j != i]) for i in mus)


def make_wcnf(hard, soft):
    wcnf = WCNF()
    for cl in hard:
        wcnf.append(cl)
    for cl in soft:
        wcnf.append(cl, weight=1)
    return wcnf


@pytest.mark.parametrize('solver', ['m22', 'g3', 'cd19'])
def test_musx_small(solver):
    soft = [[1], [-1, 2], [-2], [3], [-3, 4]]
    with MUSX(make_wcnf([], soft), solver=solver, verbosity=0) as musx:
        mus = musx.compute()
    assert sorted(mus) == [1, 2, 3]
    assert is_mus([], soft, mus)


def test_musx_with_hard_clauses():
    hard = [[-1, 2]]
    soft = [[1], [3], [-2], [-3, 1]]
    with MUSX(make_wcnf(hard, soft), verbosity=0) as musx:
        mus = musx.compute()
    # two MUSes exist: {1, 3} and {2, 3, 4}; either is a valid answer
    assert sorted(mus) in ([1, 3], [2, 3, 4])
    assert is_mus(hard, soft, mus)


def test_musx_satisfiable_returns_none():
    soft = [[1, 2], [-1], [2, 3]]
    with MUSX(make_wcnf([], soft), verbosity=0) as musx:
        assert musx.compute() is None


def test_musx_accepts_plain_cnf():
    cnf = CNF(from_clauses=[[1], [-1, 2], [-2], [3]])
    with MUSX(cnf, verbosity=0) as musx:
        mus = musx.compute()
    assert sorted(mus) == [1, 2, 3]


def test_musx_pigeonhole():
    php = PHP(3)
    soft = php.clauses
    with MUSX(make_wcnf([], soft), verbosity=0) as musx:
        mus = musx.compute()
    assert is_mus([], soft, mus)


@pytest.mark.parametrize('seed', range(5))
def test_musx_random_3cnf(seed):
    rng = random.Random(seed)
    nv, nc = 8, 60
    while True:
        soft = [[v * rng.choice([-1, 1]) for v in rng.sample(range(1, nv + 1), 3)] for _ in range(nc)]
        with Solver(bootstrap_with=soft) as s:
            if not s.solve():
                break
    with MUSX(make_wcnf([], soft), verbosity=0) as musx:
        mus = musx.compute()
    assert mus and is_mus([], soft, mus)


def test_musx_oracle_time_and_delete():
    musx = MUSX(make_wcnf([], [[1], [-1]]), verbosity=0)
    assert sorted(musx.compute()) == [1, 2]
    assert musx.oracle_time() >= 0
    musx.delete()
    assert musx.oracle is None
    musx.delete()  # deleting twice must be safe
