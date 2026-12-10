import pytest

from pysat.solvers import Solver, ergo_present

solvers = ['cadical103',
           'cadical153',
           'cadical195',
           'cadical300',
           'ergo',
           'gluecard3',
           'gluecard4',
           'glucose3',
           'glucose4',
           'glucose42',
           'lingeling',
           'maplechrono',
           'maplecm',
           'maplesat',
           'mergesat3',
           'minicard',
           'minisat22',
           'minisat-gh',
           'minisatep']

if not ergo_present:  # not built on every platform
    solvers.remove('ergo')

# assumptions are documented as iterable(int), not only lists
containers = [list, tuple, set, frozenset, iter]

clauses = [[1, 2], [1, -2], [2, -3], [-2, -3]]  # implies 1 and -3


@pytest.mark.parametrize('name', solvers)
@pytest.mark.parametrize('container', containers)
def test_core_after_solve(name, container):
    with Solver(name=name, bootstrap_with=clauses) as solver:
        assert solver.solve(assumptions=container([-1, 3, 4])) is False

        core = solver.get_core()
        assert core and set(core) <= {-1, 3, 4}

        # the core on its own must be unsatisfiable
        assert solver.solve(assumptions=core) is False


@pytest.mark.parametrize('name', [s for s in solvers if s != 'lingeling'])
@pytest.mark.parametrize('container', containers)
def test_core_after_solve_limited(name, container):
    # lingeling does not support limited solving
    with Solver(name=name, bootstrap_with=clauses) as solver:
        assert solver.solve_limited(assumptions=container([-1, 4])) is False
        assert solver.get_core() == [-1]


@pytest.mark.parametrize('name', solvers)
@pytest.mark.parametrize('container', containers)
def test_sat_with_assumptions(name, container):
    with Solver(name=name, bootstrap_with=clauses) as solver:
        assert solver.solve(assumptions=container([1, -3, 4])) is True
        model = solver.get_model()
        assert {1, -3, 4} <= set(model)
