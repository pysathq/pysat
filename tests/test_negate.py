import itertools
import random
import pytest
from pysat.formula import CNF
from pysat.solvers import Solver


def satisfiable(clauses, assumptions):
    with Solver(bootstrap_with=clauses) as s:
        return s.solve(assumptions=assumptions)


def check_negation(clauses, nv):
    """
        The negation must be satisfied by exactly those assignments of the
        original variables that falsify the original formula.
    """

    neg = CNF(from_clauses=clauses).negate(topv=nv)

    for bits in itertools.product([False, True], repeat=nv):
        assumps = [v if b else -v for v, b in zip(range(1, nv + 1), bits)]
        assert satisfiable(clauses, assumps) != satisfiable(neg.clauses, assumps)


def test_negate_empty_formula_is_unsatisfiable():
    neg = CNF().negate()
    assert neg.clauses == [[]]


@pytest.mark.parametrize('clauses', [[[]], [[], []], [[1], []], [[1, 2], [], [-1]]])
def test_negate_formula_with_empty_clause_is_a_tautology(clauses):
    neg = CNF(from_clauses=clauses).negate()

    assert neg.clauses == []
    assert neg.auxvars == [] and neg.enclits == []


def test_negate_docstring_example():
    neg = CNF(from_clauses=[[-1, 2], [3]]).negate()
    assert neg.clauses == [[1, -4], [-2, -4], [-1, 2, 4], [4, -3]]
    assert neg.auxvars == [4]
    assert neg.enclits == [4, -3]


@pytest.mark.parametrize('seed', range(30))
def test_negate_matches_brute_force(seed):
    rng = random.Random(seed)
    nv = 4
    clauses = [[v if rng.random() < 0.5 else -v for v in rng.sample(range(1, nv + 1), rng.randint(1, 3))]
               for _ in range(rng.randint(1, 5))]
    check_negation(clauses, nv)


def test_negate_with_given_top_variable():
    neg = CNF(from_clauses=[[1, 2], [-1]]).negate(topv=10)
    assert all(abs(l) > 10 for l in neg.auxvars)
