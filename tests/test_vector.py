"""Correctness and variable numbering checks for the vector and matrix
encodings."""
from itertools import product
import operator

import pytest

from pysat.formula import IDPool
from pysat.solvers import Solver
from pysat.vector import MatEnc, VecEnc


# both encodings, for the tests that apply to each of them
ENCODINGS = [pytest.param(VecEnc.lex_leq, id='lex_leq'),
             pytest.param(VecEnc.lex_lt, id='lex_lt')]

# each encoding, together with the comparison of tuples it should match
METHODS = [pytest.param(VecEnc.lex_leq, operator.le, id='lex_leq'),
           pytest.param(VecEnc.lex_lt, operator.lt, id='lex_lt')]

# vectors containing something other than a literal
NOT_LITERALS = [pytest.param([0, 1], [2, 3], id='zero'),
                pytest.param([1, 2], [3, 1.5], id='float'),
                pytest.param([1, 'x'], [2, 3], id='string'),
                pytest.param([True, 2], [3, 4], id='bool')]

# vectors given as other iterables than lists
ITERABLES = [pytest.param((1, -2), (3, 4), id='tuples'),
             pytest.param((1, -2), [3, 4], id='tuple_and_list'),
             pytest.param(range(1, 3), range(3, 5), id='ranges')]

# vectors that share variables or repeat a literal
SHARED = [pytest.param([1, 2, -3], [2, 1, 3], id='swapped'),
          pytest.param([1, 1], [1, -1], id='repeated'),
          pytest.param([1, -2], [1, -2], id='identical'),
          pytest.param([-1, 2, 1], [1], id='longer')]

# empty vectors, with the clauses expected from lex_leq and from lex_lt: an
# empty vector is smaller than any other one, and an empty clause makes the
# formula unsatisfiable
EMPTY = [pytest.param([], [], [], [[]], id='both_empty'),
         pytest.param([], [1, 2], [], [], id='a_empty'),
         pytest.param([1, 2], [], [[]], [[]], id='b_empty')]

# vectors of different lengths, with the number of clauses expected from
# either encoding: 3k - 2 if a is shorter, and 3k - 1 if a is longer, where
# k is the shorter length
UNEQUAL = [pytest.param(2, 4, 4, id='a_shorter'),
           pytest.param(4, 2, 5, id='a_longer'),
           pytest.param(1, 3, 1, id='a_single'),
           pytest.param(3, 1, 2, id='b_single')]


def vectors(n, m):
    """
        Two vectors of lengths ``n`` and ``m`` over distinct variables, with
        literals of both signs.
    """

    a = [i if i % 2 else -i for i in range(1, n + 1)]
    b = [-i if i % 2 else i for i in range(n + 1, n + m + 1)]

    return a, b


def check(method, compare, a, b, **kwargs):
    """
        Check that the encoding is satisfiable under exactly those
        assignments of the input variables under which ``compare`` holds for
        the values of the two vectors.
    """

    cnf = method(a, b, **kwargs)
    inputs = sorted(set(abs(lit) for lit in a + b))

    with Solver(name='g3', bootstrap_with=cnf.clauses) as solver:
        for bits in product((False, True), repeat=len(inputs)):
            value = dict(zip(inputs, bits))
            assumptions = [v if value[v] else -v for v in inputs]
            left = tuple(value[abs(lit)] == (lit > 0) for lit in a)
            right = tuple(value[abs(lit)] == (lit > 0) for lit in b)
            expected = compare(left, right)

            assert solver.solve(assumptions=assumptions) == expected, (
                'wrong result for {0} and {1}'.format(left, right))

    return cnf


def helper_vars(cnf, a, b):
    """
        The variables of the encoding that do not occur in the vectors.
    """

    inputs = set(abs(lit) for lit in a + b)

    return sorted(set(abs(lit) for cl in cnf.clauses for lit in cl) - inputs)


def test_lex_leq_example():
    # the example from the docstring of lex_leq
    cnf = VecEnc.lex_leq([1, 2], [3, 4])
    assert cnf.clauses == [[-1, 3], [-1, 5], [3, 5], [-5, -2, 4]]
    assert cnf.nv == 5


def test_lex_lt_example():
    # the example from the docstring of lex_lt
    cnf = VecEnc.lex_lt([1, 2], [3, 4])
    assert cnf.clauses == [[-1, 3], [-1, 5], [3, 5], [-5, -2], [-5, 4]]
    assert cnf.nv == 5


def test_vecenc_example():
    # the example from the docstring of VecEnc
    vpool = IDPool(occupied=[[5, 10]])
    cnf = VecEnc.lex_leq([1, 2], [3, 4], vpool=vpool)
    assert cnf.clauses == [[-1, 3], [-1, 11], [3, 11], [-11, -2, 4]]
    assert cnf.nv == vpool.top == 11


@pytest.mark.parametrize('method', ENCODINGS)
@pytest.mark.parametrize('a, b', NOT_LITERALS)
def test_lex_not_literals(method, a, b):
    with pytest.raises(ValueError):
        method(a, b)


@pytest.mark.parametrize('method', ENCODINGS)
def test_lex_top_id_and_vpool(method):
    with pytest.raises(AssertionError):
        method([1], [2], top_id=5, vpool=IDPool())


@pytest.mark.parametrize('method', ENCODINGS)
def test_lex_inputs_unchanged(method):
    a, b = [1, -2, 3], [4, 5]
    method(a, b)
    assert a == [1, -2, 3] and b == [4, 5]


@pytest.mark.parametrize('method', ENCODINGS)
@pytest.mark.parametrize('a, b', ITERABLES)
def test_lex_iterables(method, a, b):
    # other iterables give the same encoding as lists
    assert method(a, b).clauses == method(list(a), list(b)).clauses


@pytest.mark.parametrize('method', ENCODINGS)
def test_lex_numpy(method):
    numpy = pytest.importorskip('numpy')

    a, b = numpy.array([1, -2]), numpy.array([3, 4])
    cnf = method(a, b)
    assert cnf.clauses == method([1, -2], [3, 4]).clauses

    # the clauses contain plain ints, not numpy integers
    assert all(type(lit) is int for cl in cnf.clauses for lit in cl)


@pytest.mark.parametrize('method, compare', METHODS)
@pytest.mark.parametrize('n, m', list(product(range(5), repeat=2)))
def test_lex_lengths(method, compare, n, m):
    a, b = vectors(n, m)
    check(method, compare, a, b)


@pytest.mark.parametrize('method, compare', METHODS)
@pytest.mark.parametrize('a, b', SHARED)
def test_lex_shared_variables(method, compare, a, b):
    check(method, compare, a, b)


@pytest.mark.parametrize('a, b, leq, lt', EMPTY)
def test_lex_empty(a, b, leq, lt):
    assert VecEnc.lex_leq(a, b).clauses == leq
    assert VecEnc.lex_lt(a, b).clauses == lt


@pytest.mark.parametrize('method', ENCODINGS)
def test_lex_empty_numbering(method):
    # no helper variables, so nv is the largest input variable or top_id
    assert method([], []).nv == 0
    assert method([], [], top_id=7).nv == 7
    assert method([1, 2], []).nv == 2

    # the pool is not moved if there is nothing to number
    pool = IDPool(start_from=4)
    assert method([], [], vpool=pool).nv == pool.top == 3

    # but it is still raised past inputs that did not come from it
    pool = IDPool()
    assert method([1, 2], [], vpool=pool).nv == pool.top == 2


@pytest.mark.parametrize('n', range(1, 6))
def test_lex_size(n):
    a, b = vectors(n, n)

    cnf = VecEnc.lex_leq(a, b)
    assert len(helper_vars(cnf, a, b)) == n - 1
    assert len(cnf.clauses) == 3 * n - 2

    cnf = VecEnc.lex_lt(a, b)
    assert len(helper_vars(cnf, a, b)) == n - 1
    assert len(cnf.clauses) == 3 * n - 1


@pytest.mark.parametrize('n, m, nof_clauses', UNEQUAL)
def test_lex_size_unequal(n, m, nof_clauses):
    # if the lengths differ, they decide the strictness, so both encodings
    # produce the same clauses, and only the shorter length counts
    a, b = vectors(n, m)

    for method in (VecEnc.lex_leq, VecEnc.lex_lt):
        cnf = method(a, b)
        assert len(helper_vars(cnf, a, b)) == min(n, m) - 1
        assert len(cnf.clauses) == nof_clauses


@pytest.mark.parametrize('method, compare', METHODS)
def test_lex_top_id(method, compare):
    a, b = vectors(4, 4)

    # the helper variables come right after top_id
    cnf = check(method, compare, a, b, top_id=20)
    assert helper_vars(cnf, a, b) == [21, 22, 23]
    assert cnf.nv == 23

    # a top_id below the input variables is raised above them
    cnf = check(method, compare, a, b, top_id=3)
    assert helper_vars(cnf, a, b) == [9, 10, 11]
    assert cnf.nv == 11

    # without helper variables, nv still covers top_id
    cnf = method([1], [2], top_id=20)
    assert cnf.nv == 20

    # with different lengths, only the shorter vector gets helper variables
    for n, m in ((4, 2), (2, 4)):
        a, b = vectors(n, m)
        cnf = check(method, compare, a, b, top_id=20)
        assert helper_vars(cnf, a, b) == [21]
        assert cnf.nv == 21


@pytest.mark.parametrize('method, compare', METHODS)
def test_lex_vpool(method, compare):
    # inputs taken from the pool: the pool moves past the helper variables
    pool = IDPool()

    a = [pool.id(('a', i)) for i in range(3)]
    b = [pool.id(('b', i)) for i in range(3)]
    cnf = check(method, compare, a, b, vpool=pool)
    assert helper_vars(cnf, a, b) == [7, 8]
    assert cnf.nv == pool.top == 8
    assert pool.id('next') == 9

    # occupied ranges are skipped, even when an input reaches into one
    pool = IDPool(occupied=[[5, 10]])
    a, b = [1, 2, 3], [4, 7, 8]
    cnf = check(method, compare, a, b, vpool=pool)
    assert helper_vars(cnf, a, b) == [11, 12]
    assert cnf.nv == pool.top == 12

    # inputs not taken from the pool are not handed out again
    pool = IDPool()
    a, b = [1, 2], [3, 4]
    cnf = check(method, compare, a, b, vpool=pool)
    assert helper_vars(cnf, a, b) == [5]
    assert cnf.nv == pool.top == 5

    # with different lengths, only the shorter vector gets helper variables
    pool = IDPool()
    a = [pool.id(('a', i)) for i in range(4)]
    b = [pool.id(('b', i)) for i in range(2)]
    cnf = check(method, compare, a, b, vpool=pool)
    assert helper_vars(cnf, a, b) == [7]
    assert cnf.nv == pool.top == 7


def is_subset(left, right):
    """
        Whether vector ``left`` is a subset of vector ``right``, i.e.
        ``right`` is true wherever ``left`` is.
    """

    for x, y in zip(left, right):
        if x and not y:
            return False

    return True


def is_proper_subset(left, right):
    """
        Whether vector ``left`` is a subset of vector ``right`` and the two
        vectors differ.
    """

    return is_subset(left, right) and left != right


def test_subset_example():
    # the examples from the docstring of subset
    assert VecEnc.subset([1, 2], [3, 4]).clauses == [[-1, 3], [-2, 4]]

    cnf = VecEnc.subset([1, 2], [3, 4], strict=True)
    assert cnf.clauses[2:] == [[-5, -1], [-5, 3], [-6, -2], [-6, 4], [5, 6]]
    assert cnf.nv == 6


@pytest.mark.parametrize('strict', [False, True])
@pytest.mark.parametrize('n', range(5))
def test_subset(strict, n):
    # n = 0 included: two empty vectors are equal, so the empty vector is a
    # subset of itself, but not a proper one
    a, b = vectors(n, n)
    compare = is_proper_subset if strict else is_subset

    check(VecEnc.subset, compare, a, b, strict=strict)


@pytest.mark.parametrize('strict', [False, True])
def test_subset_shared_variables(strict):
    compare = is_proper_subset if strict else is_subset

    check(VecEnc.subset, compare, [1, -2, 3], [1, 2, -1], strict=strict)
    check(VecEnc.subset, compare, [1, -2], [1, -2], strict=strict)


def test_subset_numbering():
    a, b = vectors(3, 3)

    # the non-strict encoding has no helper variables
    cnf = VecEnc.subset(a, b, top_id=20)
    assert helper_vars(cnf, a, b) == []
    assert cnf.nv == 20

    # the strict one has one per position, right after top_id
    cnf = VecEnc.subset(a, b, strict=True, top_id=20)
    assert helper_vars(cnf, a, b) == [21, 22, 23]
    assert cnf.nv == 23

    # with a pool, occupied ranges are skipped and the pool moves on
    pool = IDPool(occupied=[[7, 10]])
    cnf = VecEnc.subset(a, b, strict=True, vpool=pool)
    assert helper_vars(cnf, a, b) == [11, 12, 13]
    assert cnf.nv == pool.top == 13

    with pytest.raises(AssertionError):
        VecEnc.subset(a, b, top_id=5, vpool=IDPool())


@pytest.mark.parametrize('a, b', NOT_LITERALS)
def test_subset_not_literals(a, b):
    with pytest.raises(ValueError):
        VecEnc.subset(a, b)


def test_subset_different_lengths():
    with pytest.raises(ValueError):
        VecEnc.subset([1, 2], [3])

def is_disjoint(left, right):
    """
        Whether vectors ``left`` and ``right`` are never both true at the
        same position.
    """

    for x, y in zip(left, right):
        if x and y:
            return False

    return True


def test_disjoint_example():
    # the example from the docstring of disjoint
    cnf = VecEnc.disjoint([1, 2, 3], [4, 5, 6])
    assert cnf.clauses == [[-1, -4], [-2, -5], [-3, -6]]
    assert cnf.nv == 6


@pytest.mark.parametrize('n', range(5))
def test_disjoint(n):
    a, b = vectors(n, n)
    check(VecEnc.disjoint, is_disjoint, a, b)


def test_disjoint_shared_variables():
    check(VecEnc.disjoint, is_disjoint, [1, -2, 3], [-1, 2, 1])
    check(VecEnc.disjoint, is_disjoint, [1, -2], [1, -2])


def test_disjoint_numbering():
    # there are no helper variables, so nv is the largest input variable,
    # or top_id if it is larger
    a, b = vectors(3, 3)

    cnf = VecEnc.disjoint(a, b, top_id=20)
    assert helper_vars(cnf, a, b) == []
    assert cnf.nv == 20

    # a pool is moved past the input variables
    pool = IDPool()
    cnf = VecEnc.disjoint(a, b, vpool=pool)
    assert cnf.nv == pool.top == 6

    with pytest.raises(AssertionError):
        VecEnc.disjoint(a, b, top_id=5, vpool=IDPool())


@pytest.mark.parametrize('a, b', NOT_LITERALS)
def test_disjoint_not_literals(a, b):
    with pytest.raises(ValueError):
        VecEnc.disjoint(a, b)


def test_disjoint_different_lengths():
    with pytest.raises(ValueError):
        VecEnc.disjoint([1, 2], [3])

def intersection_count(left, right):
    """
        The number of positions where vectors ``left`` and ``right`` are
        both true.
    """

    count = 0
    for x, y in zip(left, right):
        if x and y:
            count += 1

    return count


def within(count, lower, upper):
    """
        Whether ``count`` is between ``lower`` and ``upper``, where a bound
        of ``None`` is not checked.
    """

    if lower is not None and count < lower:
        return False

    if upper is not None and count > upper:
        return False

    return True


# bounds that are not integers, out of range or inverted, for vectors of
# length 2
BAD_BOUNDS = [pytest.param(3, None, id='lower_too_large'),
              pytest.param(None, -1, id='negative_upper'),
              pytest.param(2, 1, id='inverted'),
              pytest.param(1.5, None, id='float'),
              pytest.param(None, '1', id='string'),
              pytest.param(True, None, id='bool')]


def test_intersection_size_example():
    # the example from the docstring of intersection_size
    cnf = VecEnc.intersection_size([1, 2], [3, 4], lower=1)

    with Solver(bootstrap_with=cnf) as solver:
        assert not solver.solve(assumptions=[1, -2, -3, 4])
        assert solver.solve(assumptions=[1, 2, 3, -4])


@pytest.mark.parametrize('n', range(5))
def test_intersection_size(n):
    # every valid combination of bounds, including ones that always hold,
    # like a lower bound of -1 or an upper bound of n + 1
    a, b = vectors(n, n)

    for lower in [None] + list(range(-1, n + 1)):
        for upper in [None] + list(range(0, n + 2)):
            if lower is None and upper is None:
                continue
            if lower is not None and upper is not None and lower > upper:
                continue

            def compare(left, right):
                return within(intersection_count(left, right), lower, upper)

            check(VecEnc.intersection_size, compare, a, b,
                  lower=lower, upper=upper)


def test_intersection_size_shared_variables():
    def compare(left, right):
        return within(intersection_count(left, right), 1, 1)

    check(VecEnc.intersection_size, compare, [1, -2, 3], [-1, 2, 1],
          lower=1, upper=1)
    check(VecEnc.intersection_size, compare, [1, -2], [1, -2],
          lower=1, upper=1)


def test_intersection_size_always_holds():
    # a bound that always holds adds no clauses
    a, b = vectors(3, 3)

    assert VecEnc.intersection_size(a, b, lower=0).clauses == []
    assert VecEnc.intersection_size(a, b, upper=3).clauses == []
    assert VecEnc.intersection_size(a, b, lower=-1, upper=5).clauses == []


def test_intersection_size_numbering():
    a, b = vectors(3, 3)

    # one helper variable per position comes right after top_id, and the
    # cardinality encoding numbers its own helpers after them
    cnf = VecEnc.intersection_size(a, b, upper=1, top_id=20)
    assert helper_vars(cnf, a, b)[:3] == [21, 22, 23]
    assert cnf.nv == max(helper_vars(cnf, a, b))

    # with a pool, occupied ranges are skipped and the pool moves on
    pool = IDPool(occupied=[[7, 10]])
    cnf = VecEnc.intersection_size(a, b, upper=1, vpool=pool)
    assert helper_vars(cnf, a, b)[:3] == [11, 12, 13]
    assert cnf.nv == pool.top == max(helper_vars(cnf, a, b))

    with pytest.raises(AssertionError):
        VecEnc.intersection_size(a, b, upper=1, top_id=5, vpool=IDPool())


def test_intersection_size_no_bound():
    with pytest.raises(AssertionError):
        VecEnc.intersection_size([1, 2], [3, 4])


@pytest.mark.parametrize('lower, upper', BAD_BOUNDS)
def test_intersection_size_bad_bounds(lower, upper):
    with pytest.raises(ValueError):
        VecEnc.intersection_size([1, 2], [3, 4], lower=lower, upper=upper)


@pytest.mark.parametrize('a, b', NOT_LITERALS)
def test_intersection_size_not_literals(a, b):
    with pytest.raises(ValueError):
        VecEnc.intersection_size(a, b, upper=1)


def test_intersection_size_different_lengths():
    with pytest.raises(ValueError):
        VecEnc.intersection_size([1, 2], [3], upper=1)

def difference_count(left, right):
    """
        The number of positions where vectors ``left`` and ``right``
        differ.
    """

    count = 0
    for x, y in zip(left, right):
        if x != y:
            count += 1

    return count


def test_hamming_distance_example():
    # the example from the docstring of hamming_distance
    cnf = VecEnc.hamming_distance([1, 2], [3, 4], upper=1)

    with Solver(bootstrap_with=cnf) as solver:
        assert not solver.solve(assumptions=[1, 2, -3, -4])
        assert solver.solve(assumptions=[1, 2, 3, -4])


@pytest.mark.parametrize('n', range(5))
def test_hamming_distance(n):
    # every valid combination of bounds, including ones that always hold,
    # like a lower bound of -1 or an upper bound of n + 1
    a, b = vectors(n, n)

    for lower in [None] + list(range(-1, n + 1)):
        for upper in [None] + list(range(0, n + 2)):
            if lower is None and upper is None:
                continue
            if lower is not None and upper is not None and lower > upper:
                continue

            def compare(left, right):
                return within(difference_count(left, right), lower, upper)

            check(VecEnc.hamming_distance, compare, a, b,
                  lower=lower, upper=upper)


def test_hamming_distance_shared_variables():
    def compare(left, right):
        return within(difference_count(left, right), 1, 1)

    # a vector never differs from itself, and always differs from its
    # negation in every position
    check(VecEnc.hamming_distance, compare, [1, -2, 3], [-1, 2, 1],
          lower=1, upper=1)
    check(VecEnc.hamming_distance, compare, [1, -2], [1, -2],
          lower=1, upper=1)
    check(VecEnc.hamming_distance, compare, [1], [-1], lower=1, upper=1)


def test_hamming_distance_always_holds():
    # a bound that always holds adds no clauses
    a, b = vectors(3, 3)

    assert VecEnc.hamming_distance(a, b, lower=0).clauses == []
    assert VecEnc.hamming_distance(a, b, upper=3).clauses == []
    assert VecEnc.hamming_distance(a, b, lower=-1, upper=5).clauses == []


def test_hamming_distance_numbering():
    a, b = vectors(3, 3)

    # one helper variable per position comes right after top_id, and the
    # cardinality encoding numbers its own helpers after them
    cnf = VecEnc.hamming_distance(a, b, upper=1, top_id=20)
    assert helper_vars(cnf, a, b)[:3] == [21, 22, 23]
    assert cnf.nv == max(helper_vars(cnf, a, b))

    # with a pool, occupied ranges are skipped and the pool moves on
    pool = IDPool(occupied=[[7, 10]])
    cnf = VecEnc.hamming_distance(a, b, upper=1, vpool=pool)
    assert helper_vars(cnf, a, b)[:3] == [11, 12, 13]
    assert cnf.nv == pool.top == max(helper_vars(cnf, a, b))

    with pytest.raises(AssertionError):
        VecEnc.hamming_distance(a, b, upper=1, top_id=5, vpool=IDPool())


def test_hamming_distance_no_bound():
    with pytest.raises(AssertionError):
        VecEnc.hamming_distance([1, 2], [3, 4])


@pytest.mark.parametrize('lower, upper', BAD_BOUNDS)
def test_hamming_distance_bad_bounds(lower, upper):
    with pytest.raises(ValueError):
        VecEnc.hamming_distance([1, 2], [3, 4], lower=lower, upper=upper)


@pytest.mark.parametrize('a, b', NOT_LITERALS)
def test_hamming_distance_not_literals(a, b):
    with pytest.raises(ValueError):
        VecEnc.hamming_distance(a, b, upper=1)


def test_hamming_distance_different_lengths():
    with pytest.raises(ValueError):
        VecEnc.hamming_distance([1, 2], [3], upper=1)

#
#==============================================================================
# MatEnc
# matrix shapes, as numbers of rows and columns
SHAPES = [pytest.param(1, 1, id='1x1'),
          pytest.param(1, 3, id='1x3'),
          pytest.param(3, 1, id='3x1'),
          pytest.param(2, 3, id='2x3'),
          pytest.param(3, 3, id='3x3')]


def matrix(n, m, start=1):
    """
        An ``n x m`` matrix over the variables ``start``, ``start + 1``,
        and so on, filled row by row. Even variables are negated, so that
        the matrix has literals of both signs.
    """

    A = []
    var = start

    for _ in range(n):
        row = []
        for _ in range(m):
            row.append(var if var % 2 else -var)
            var += 1
        A.append(row)

    return A


def assignments(variables):
    """
        All assignments of the given variables, each as a dict mapping
        every variable to True or False.
    """

    for values in product((False, True), repeat=len(variables)):
        yield dict(zip(variables, values))


def literal_value(lit, assignment):
    """
        The value of literal ``lit`` under ``assignment``.
    """

    if lit > 0:
        return assignment[lit]

    return not assignment[-lit]


def test_lex_rows_example():
    # the example from the docstring of lex_rows
    cnf = MatEnc.lex_rows([[1, 2], [3, 4]])
    assert cnf.clauses == [[-1, 3], [-1, 5], [3, 5], [-5, -2, 4]]


@pytest.mark.parametrize('strict', [False, True])
@pytest.mark.parametrize('n, m', SHAPES)
def test_lex_rows(strict, n, m):
    A = matrix(n, m)
    cnf = MatEnc.lex_rows(A, strict=strict)

    check_sorted(cnf, [A], strict)


def test_lex_rows_numbering():
    # a 3 x 2 matrix has two pairs of neighbouring rows, with one helper
    # variable each
    A = matrix(3, 2)
    inputs = [lit for row in A for lit in row]

    # the helper variables come right after top_id
    cnf = MatEnc.lex_rows(A, top_id=20)
    assert helper_vars(cnf, inputs, []) == [21, 22]
    assert cnf.nv == 22

    # with a pool, occupied ranges are skipped and the pool moves on
    pool = IDPool(occupied=[[7, 10]])
    cnf = MatEnc.lex_rows(A, vpool=pool)
    assert helper_vars(cnf, inputs, []) == [11, 12]
    assert cnf.nv == pool.top == 12

    with pytest.raises(AssertionError):
        MatEnc.lex_rows(A, top_id=5, vpool=IDPool())


def check_sorted(cnf, groups, strict):
    """
        Try every assignment of the variables in ``groups``, where each
        group is a list of vectors. If the vectors of every group are
        lexicographically sorted, the encoding must hold. If not, it must
        fail. Python's own comparison decides which one is expected.
    """

    variables = set()
    for vectors in groups:
        for vec in vectors:
            variables.update(abs(lit) for lit in vec)
    variables = sorted(variables)

    compare = operator.lt if strict else operator.le

    with Solver(name='g3', bootstrap_with=cnf.clauses) as solver:
        for assignment in assignments(variables):
            # the assignment as literals, for the solver
            assumptions = []
            for var, is_true in assignment.items():
                assumptions.append(var if is_true else -var)

            expected = True
            for vectors in groups:
                # the values of each vector; Python compares lists
                # lexicographically, with False < True
                values = []
                for vec in vectors:
                    values.append([literal_value(lit, assignment)
                                   for lit in vec])

                # sorted if each vector compares well with the next one
                for vec, next_vec in zip(values, values[1:]):
                    if not compare(vec, next_vec):
                        expected = False

            assert solver.solve(assumptions=assumptions) == expected


def test_lex_columns_example():
    # the example from the docstring of lex_columns
    cnf = MatEnc.lex_columns([[1, 2], [3, 4]])
    assert cnf.clauses == [[-1, 2], [-1, 5], [2, 5], [-5, -3, 4]]


@pytest.mark.parametrize('strict', [False, True])
@pytest.mark.parametrize('n, m', SHAPES)
def test_lex_columns(strict, n, m):
    A = matrix(n, m)
    cnf = MatEnc.lex_columns(A, strict=strict)

    columns = []
    for j in range(m):
        columns.append([row[j] for row in A])

    check_sorted(cnf, [columns], strict)


def test_lex2_example():
    # the example from the docstring of lex2
    cnf = MatEnc.lex2([[1, 2], [3, 4]])
    assert cnf.clauses == [[-1, 3], [-1, 5], [3, 5], [-5, -2, 4],
                           [-1, 2], [-1, 6], [2, 6], [-6, -3, 4]]
    assert cnf.nv == 6


@pytest.mark.parametrize('strict', [False, True])
@pytest.mark.parametrize('n, m', SHAPES)
def test_lex2(strict, n, m):
    A = matrix(n, m)
    cnf = MatEnc.lex2(A, strict=strict)

    columns = []
    for j in range(m):
        columns.append([row[j] for row in A])

    check_sorted(cnf, [A, columns], strict)


def test_lex2_numbering():
    # in a 3 x 2 matrix, the rows get two helper variables and the columns
    # get two more, all different
    A = matrix(3, 2)
    inputs = [lit for row in A for lit in row]

    # the helper variables come right after top_id
    cnf = MatEnc.lex2(A, top_id=20)
    assert helper_vars(cnf, inputs, []) == [21, 22, 23, 24]
    assert cnf.nv == 24

    # with a pool, occupied ranges are skipped and the pool moves on
    pool = IDPool(occupied=[[7, 10]])
    cnf = MatEnc.lex2(A, vpool=pool)
    assert helper_vars(cnf, inputs, []) == [11, 12, 13, 14]
    assert cnf.nv == pool.top == 14

    with pytest.raises(AssertionError):
        MatEnc.lex2(A, top_id=5, vpool=IDPool())


def check_compose(cnf, R, A, B):
    """
        Try every assignment of the variables in ``A`` and ``B``. The
        encoding must always hold, and must force each entry of ``R`` to
        the Boolean product computed in Python: ``R[i][j]`` is true if
        ``A[i][k]`` and ``B[k][j]`` are both true for some ``k``.
    """

    variables = set()
    for row in A + B:
        variables.update(abs(lit) for lit in row)
    variables = sorted(variables)

    with Solver(name='g3', bootstrap_with=cnf.clauses) as solver:
        for assignment in assignments(variables):
            # the assignment as literals, for the solver
            assumptions = []
            for var, is_true in assignment.items():
                assumptions.append(var if is_true else -var)

            assert solver.solve(assumptions=assumptions)

            for i in range(len(R)):
                for j in range(len(R[i])):
                    expected = False
                    for k in range(len(B)):
                        a = literal_value(A[i][k], assignment)
                        b = literal_value(B[k][j], assignment)
                        if a and b:
                            expected = True

                    # R[i][j] is forced, so it cannot take the other value
                    wrong = -R[i][j] if expected else R[i][j]
                    assert not solver.solve(assumptions=assumptions + [wrong])


def test_compose_example():
    # the example from the docstring of compose
    cnf, R = MatEnc.compose([[1, 2]], [[3], [4]])
    assert R == [[5]]
    assert cnf.clauses == [[-6, 1], [-6, 3], [5, -1, -3],
                           [-7, 2], [-7, 4], [5, -2, -4], [-5, 6, 7]]


# shapes of A and B, as n, t and m, where A is an n x t matrix and B is a
# t x m matrix
COMPOSE_SHAPES = [pytest.param(1, 1, 1, id='1x1_1x1'),
                  pytest.param(1, 3, 1, id='1x3_3x1'),
                  pytest.param(3, 1, 2, id='3x1_1x2'),
                  pytest.param(2, 2, 2, id='2x2_2x2')]


@pytest.mark.parametrize('n, t, m', COMPOSE_SHAPES)
def test_compose(n, t, m):
    A = matrix(n, t)
    B = matrix(t, m, start=n * t + 1)
    cnf, R = MatEnc.compose(A, B)

    check_compose(cnf, R, A, B)


def test_compose_same_matrix():
    # A o A, e.g. the pairs of nodes connected by a path of two edges
    # for a graph with Adjacency matrix A
    A = [[1, -2], [2, 3]]
    cnf, R = MatEnc.compose(A, A)

    check_compose(cnf, R, A, A)


def test_compose_numbering():
    # a 2 x 3 matrix times a 3 x 2 matrix: R has 2 * 2 entries, and each
    # entry gets 3 helper variables, one for each k
    A = matrix(2, 3)
    B = matrix(3, 2, start=7)

    # R comes right after top_id, and then the 12 helper variables, with
    # three clauses per helper and one per entry of R
    cnf, R = MatEnc.compose(A, B, top_id=20)
    assert R == [[21, 22], [23, 24]]
    assert cnf.nv == 24 + 12
    assert len(cnf.clauses) == 3 * 12 + 4

    # with a pool, occupied ranges are skipped and the pool moves on
    pool = IDPool(occupied=[[13, 15]])
    cnf, R = MatEnc.compose(A, B, vpool=pool)
    assert R == [[16, 17], [18, 19]]
    assert cnf.nv == pool.top == 19 + 12

    with pytest.raises(AssertionError):
        MatEnc.compose(A, B, top_id=5, vpool=IDPool())


# matrices A and B where the columns of A do not match the rows of B
MISMATCHED = [pytest.param([[1, 2]], [[3]], id='too_few_rows'),
              pytest.param([[1]], [[2], [3]], id='too_many_rows')]


@pytest.mark.parametrize('A, B', MISMATCHED)
def test_compose_mismatched(A, B):
    with pytest.raises(ValueError):
        MatEnc.compose(A, B)


# inputs that are not non-empty matrices of literals
NOT_MATRICES = [pytest.param([], id='empty'),
                pytest.param([[]], id='no_columns'),
                pytest.param([[1, 2], [3]], id='uneven'),
                pytest.param([1, 2], id='vector'),
                pytest.param([[1, 0]], id='zero'),
                pytest.param([[True]], id='bool'),
                pytest.param(None, id='none')]


@pytest.mark.parametrize('A', NOT_MATRICES)
def test_not_matrices(A):
    # every method checks its input with _check_matrix
    with pytest.raises(ValueError):
        MatEnc.lex_rows(A)

    with pytest.raises(ValueError):
        MatEnc.lex_columns(A)

    with pytest.raises(ValueError):
        MatEnc.lex2(A)

    with pytest.raises(ValueError):
        MatEnc.compose(A, [[1]])

    with pytest.raises(ValueError):
        MatEnc.compose([[1]], A)


def test_matrix_tuples():
    # tuples give the same encoding as lists, and the input is not changed
    A = [[1, -2], [3, 4]]
    T = ((1, -2), (3, 4))

    assert MatEnc.lex2(T).clauses == MatEnc.lex2(A).clauses
    assert MatEnc.compose(T, T)[0].clauses == MatEnc.compose(A, A)[0].clauses
    assert A == [[1, -2], [3, 4]]
