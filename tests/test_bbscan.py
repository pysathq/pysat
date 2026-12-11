import itertools
import random

import pytest

from pysat.examples.bbscan import BBScan
from pysat.formula import CNF, And, Atom, Neg, Or

algorithms = ['enum', 'iter', 'compl', 'chunk', 'core', 'corechunk']


def brute_force_backbone(clauses):
    """
        Backbone by enumeration over the variables occurring in the clauses,
        or None if the clauses are unsatisfiable.
    """

    vs = sorted({abs(l) for cl in clauses for l in cl})
    models = []
    for bits in itertools.product([False, True], repeat=len(vs)):
        model = {v if b else -v for v, b in zip(vs, bits)}
        if all(any(l in model for l in cl) for cl in clauses):
            models.append(model)

    return sorted(set.intersection(*models), key=abs) if models else None


def random_cnf(seed, nv=6, ncls=8):
    rng = random.Random(seed)
    cnf = CNF()
    for _ in range(ncls):
        size = rng.randint(1, 3)
        cnf.append([v if rng.random() < 0.5 else -v
                    for v in rng.sample(range(1, nv + 1), size)])
    return cnf


def test_docstring_example():
    cnf = CNF(from_clauses=[[1, 2], [1, -2], [2, -3], [-2, -3]])
    with BBScan(cnf, solver='g3', rotate=True) as bbscan:
        assert bbscan.compute(algorithm='core') == [1, -3]


@pytest.mark.parametrize('algorithm', algorithms)
@pytest.mark.parametrize('rotate', [False, True])
@pytest.mark.parametrize('seed', range(15))
def test_random_vs_brute_force(algorithm, rotate, seed):
    cnf = random_cnf(seed)
    expected = brute_force_backbone(cnf.clauses)

    with BBScan(cnf, rotate=rotate) as bbscan:
        if expected is None:
            with pytest.raises(ValueError):
                bbscan.compute(algorithm=algorithm)
        else:
            assert bbscan.compute(algorithm=algorithm, chunk_size=2) == expected


@pytest.mark.parametrize('algorithm', ['chunk', 'corechunk'])
@pytest.mark.parametrize('chunk_size', [1, 3, 100, 0.25, 1.0])
def test_chunk_sizes(algorithm, chunk_size):
    cnf = random_cnf(3, nv=7, ncls=9)
    expected = brute_force_backbone(cnf.clauses)
    assert expected

    with BBScan(cnf) as bbscan:
        result = bbscan.compute(algorithm=algorithm, chunk_size=chunk_size)
        assert result == expected


@pytest.mark.parametrize('algorithm', algorithms)
@pytest.mark.parametrize('rotate', [False, True])
def test_focus_on(algorithm, rotate):
    # backbone is [1, -4]; 2 and 3 are free
    cnf = CNF(from_clauses=[[1], [2, 3], [-2, -3], [-4]])

    with BBScan(cnf, rotate=rotate) as bbscan:
        assert bbscan.compute(algorithm=algorithm, focus_on=[1, 2, 3]) == [1]


@pytest.mark.parametrize('algorithm', algorithms)
def test_unconstrained_variables(algorithm):
    # variables 4 and 5 do not occur in any clause
    cnf = CNF(from_clauses=[[1, 2], [1, -2], [2, -3], [-2, -3]])
    cnf.nv = 5

    with BBScan(cnf) as bbscan:
        assert bbscan.compute(algorithm=algorithm) == [1, -3]


@pytest.mark.parametrize('first', algorithms)
@pytest.mark.parametrize('second', algorithms)
@pytest.mark.parametrize('rotate', [False, True])
def test_repeated_compute(first, second, rotate):
    # the clauses and selectors added by one call must not affect the next
    cnf = CNF(from_clauses=[[1, 2], [1, -2], [2, -3], [-2, -3]])

    with BBScan(cnf, rotate=rotate) as bbscan:
        assert bbscan.compute(algorithm=first, chunk_size=1) == [1, -3]
        assert bbscan.compute(algorithm=second, chunk_size=1) == [1, -3]
        assert bbscan.compute(algorithm=second, focus_on=[-3]) == [-3]


@pytest.mark.parametrize('algorithm', algorithms)
def test_focus_does_not_leak_into_next_call(algorithm):
    cnf = CNF(from_clauses=[[1, -4, 3], [-3], [4, 1, -3]])
    expected = brute_force_backbone(cnf.clauses)

    with BBScan(cnf, rotate=True) as bbscan:
        assert bbscan.compute(algorithm=algorithm, focus_on=[-4]) == []
        assert bbscan.compute(algorithm=algorithm) == expected


@pytest.mark.parametrize('algorithm', algorithms)
@pytest.mark.parametrize('rotate', [False, True])
def test_repeated_literal_in_clause(algorithm, rotate):
    # a clause like [-1, -1] (e.g. from clausifying a >> ~a) is a unit
    cnf = CNF(from_clauses=[[-1, -1], [2, 3]])

    with BBScan(cnf, rotate=rotate) as bbscan:
        assert bbscan.compute(algorithm=algorithm) == [-1]


@pytest.mark.parametrize('algorithm', algorithms)
@pytest.mark.parametrize('rotate', [False, True])
def test_non_clausal_formula(algorithm, rotate):
    x, y, z = Atom('x'), Atom('y'), Atom('z')
    formula = And(Or(x, y), Or(x, Neg(y)), Or(y, Neg(z)), Or(Neg(y), Neg(z)))
    expected = brute_force_backbone([cl for cl in formula])

    with BBScan(formula, rotate=rotate) as bbscan:
        result = bbscan.compute(algorithm=algorithm, chunk_size=2)
        assert result == expected

        # x and ~z are backbone literals of the original formula
        assert set(formula.literals([x, Neg(z)])) <= set(result)


@pytest.mark.parametrize('algorithm', algorithms)
def test_unsatisfiable(algorithm):
    with BBScan(CNF(from_clauses=[[1], [-1]])) as bbscan, \
            pytest.raises(ValueError):
        bbscan.compute(algorithm=algorithm)


def test_oracle_time():
    with BBScan(CNF(from_clauses=[[1, 2], [-1]])) as bbscan:
        bbscan.compute()
        assert bbscan.oracle_time() >= 0.0
