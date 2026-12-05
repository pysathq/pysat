import itertools
import random
import pytest
from pysat.examples.primer import Primer
from pysat.formula import CNF, Formula, Neg

NV = 4


def assignments():
    return list(itertools.product([False, True], repeat=NV))


def holds(lits, bits):
    return any(bits[abs(l) - 1] == (l > 0) for l in lits)


def models_of(clauses):
    return {b for b in assignments() if all(holds(c, b) for c in clauses)}


def candidates():
    lits = [l for v in range(1, NV + 1) for l in (v, -v)]
    for k in range(1, NV + 1):
        for s in itertools.combinations(lits, k):
            if len({abs(l) for l in s}) == k:
                yield frozenset(s)


def brute_force_primes(clauses, implicates):
    """
        Prime implicates: inclusion-minimal clauses implied by the formula.
        Prime implicants: inclusion-minimal terms that imply the formula.
    """

    ms = models_of(clauses)

    if implicates:
        found = [s for s in candidates() if all(holds(s, b) for b in ms)]
    else:
        found = [s for s in candidates()
                 if all(b in ms for b in assignments()
                        if all(b[abs(l) - 1] == (l > 0) for l in s))]

    return {s for s in found if not any(t < s for t in found)}


def enumerate_primes(clauses, implicates, **kwargs):
    with Primer(CNF(from_clauses=clauses), implicates=implicates, **kwargs) as p:
        return [frozenset(prime) for prime in p.enumerate()]


@pytest.mark.parametrize('implicates', [True, False])
@pytest.mark.parametrize('opts', [
    dict(), dict(search='bin'), dict(solver='m22'), dict(unsorted=True),
    dict(adapt=True, exhaust=True, minz=True),
])
@pytest.mark.parametrize('seed', range(8))
def test_primer_matches_brute_force(implicates, opts, seed):
    rng = random.Random(seed)
    clauses = [[v if rng.random() < 0.5 else -v for v in rng.sample(range(1, NV + 1), rng.randint(1, 3))]
               for _ in range(rng.randint(1, 5))]

    # Primer targets non-constant formulas
    n = len(models_of(clauses))
    if n == 0 or n == 2 ** NV:
        pytest.skip('constant formula')

    got = enumerate_primes(clauses, implicates, **opts)
    assert len(got) == len(set(got))
    assert set(got) == brute_force_primes(clauses, implicates)


@pytest.mark.parametrize('implicates', [True, False])
@pytest.mark.parametrize('clause', [[-1], [-2], [-3], [1], [3]])
def test_primer_single_unit_clause(implicates, clause):
    # the formula is a single literal, which is its own (only) prime
    assert enumerate_primes([clause], implicates) == [frozenset(clause)]


@pytest.mark.parametrize('lit', [-1, -3, 1, 3])
def test_unit_clause_cnf_keeps_nv_after_clausification(lit):
    Formula.cleanup()
    cnf = CNF(from_clauses=[[lit]])
    Neg(cnf).clausify()

    # variables 1..abs(lit) are all reported, whatever the polarity
    assert cnf.nv == abs(lit)
    assert sorted(cnf.atoms()) == list(range(1, abs(lit) + 1))
    Formula.cleanup()
