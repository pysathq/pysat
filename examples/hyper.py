#!/usr/bin/env python
#-*- coding:utf-8 -*-
##
## hyper.py
##
##  Created on: Dec 11, 2026
##      Author: Alexey Ignatiev
##      E-mail: alexey.ignatiev@monash.edu
##

"""
    ===============
    List of classes
    ===============

    .. autosummary::
        :nosignatures:

        Hyper

    ==================
    Module description
    ==================

    A Python reimplementation of Hyper, a solver for propositional abduction
    based on *implicit hitting set enumeration* [1]_, which was originally
    written in C++. Given a background theory :math:`T`, a set of hypotheses
    :math:`H`, each hypothesis being a clause associated with a cost, and a
    set of manifestations :math:`M`, the goal is to find a minimum-cost
    *explanation* of the manifestations, i.e. a set :math:`S\\subseteq H` such
    that :math:`T\\wedge S` is consistent and :math:`T\\wedge S\\models M`.

    Similarly to AbHS [2]_, Hyper iteratively computes minimum-cost hitting
    sets of the sets of hypotheses collected so far and checks whether each
    such *candidate* set entails the manifestations. In contrast to AbHS,
    Hyper picks the candidates subject to the formula :math:`T\\wedge M`,
    which guarantees their consistency and saves one SAT oracle call per
    iteration. If a candidate :math:`S` does not entail :math:`M`, a model of
    :math:`T\\wedge S\\wedge\\neg{M}` serves as a *counterexample*: the
    hypotheses it falsifies form a new set to hit.

    .. [1] Alexey Ignatiev, Antonio Morgado, Joao Marques-Silva.
        *Propositional Abduction with Implicit Hitting Sets*. ECAI 2016.
        pp. 1327-1335

    .. [2] Paul Saikko, Johannes P. Wallner, Matti Jarvisalo. *Implicit
        Hitting Set Algorithms for Reasoning Beyond NP*. KR 2016.

    The file provides a class :class:`Hyper`, which implements the algorithm
    as well as the two improvements of Hyper* described in [1]_. An input
    problem is to be given as a :class:`.WCNF` formula, whose hard clauses
    represent the theory and whose soft clauses represent the hypotheses
    (weights of the soft clauses are the costs of the hypotheses), and a list
    of literals representing the manifestations.

    The implementation can be used as an executable (the list of available
    command-line options can be shown using ``hyper.py -h``) in the following
    way:

    ::

        $ cat problem.abd
        p wcnf 4 5 4
        m 4 0
        4 -1 4 0
        4 -2 -3 4 0
        1 1 0
        1 2 0
        1 3 0

        $ hyper.py problem.abd
        s OPTIMUM FOUND
        o 1
        v 1 0

    Here, the line starting with ``m`` lists the manifestations. The other
    lines follow the standard WCNF format: the hard clauses are the theory
    while the soft clauses are the hypotheses. The explanation is reported as
    a list of hypotheses, each identified by its position among the soft
    clauses of the input formula.

    Alternatively, the algorithm can be accessed and invoked through the
    standard ``import`` interface of Python, e.g.

    .. code-block:: python

        >>> from pysat.examples.hyper import Hyper
        >>> from pysat.formula import WCNF
        >>>
        >>> wcnf = WCNF()
        >>> wcnf.extend([[-1, 4], [-2, -3, 4]])  # theory
        >>> wcnf.extend([[1], [2], [3]], weights=[1, 1, 1])  # hypotheses
        >>>
        >>> with Hyper(wcnf, manifest=[4]) as hyper:
        ...     for expl in hyper.enumerate():
        ...         print('explanation {0} has cost {1}'.format(expl, hyper.cost))
        explanation [1] has cost 1
        explanation [2, 3] has cost 2

    As can be seen in the example above, the solver can be instructed either
    to compute one minimum-cost explanation, or to enumerate the
    subset-minimal explanations in the order of their cost. Alternatively,
    subset-minimal explanations can be enumerated in an arbitrary order, with
    the use of either an MCS enumerator or a pure SAT solver instead of a
    MaxSAT solver.

    ==============
    Module details
    ==============
"""

#
#==============================================================================
from __future__ import print_function
import getopt
import os
from pysat.examples.hitman import Atom, Hitman
from pysat.examples.rc2 import RC2
from pysat.formula import WCNF
from pysat.solvers import Solver
import re
import sys


#
#==============================================================================
class Hyper(object):
    """
        A Python version of Hyper [1]_, an implicit hitting set based
        algorithm for propositional abduction. Given a theory, a set of
        hypotheses, and a set of manifestations, this class can be used to
        compute a minimum-cost explanation of the manifestations, or to
        enumerate the explanations in the order of their cost.

        The theory and the hypotheses are to be given as a :class:`.WCNF`
        formula: its hard clauses form the theory while its soft clauses are
        the hypotheses, weights of the soft clauses being the costs of the
        hypotheses. The manifestations are given as a list of literals
        ``manifest``, all of which must hold.

        Each hypothesis is represented by a unique selector variable.
        Minimum-cost hitting sets of the selectors are computed by
        :class:`.Hitman`, which in turn uses :class:`.RC2` as a MaxSAT solver,
        subject to the theory, the manifestations, and the hypotheses relaxed
        by their selectors. As a result, each hitting set represents a set of
        hypotheses consistent with the theory and the manifestations. Another
        SAT oracle checks whether a hitting set entails the manifestations.
        In this oracle, only the non-unit hypotheses are relaxed while unit
        ones are assumed directly. Also, the oracle prefers to satisfy the
        hypotheses and, if it supports setting variable activities (e.g.
        :class:`.Glucose3` or :class:`.Minisat22`), it decides on them first,
        similarly to the original implementation. Boolean parameters ``adapt``,
        ``exhaust``, and ``minz`` control whether or not :class:`.RC2` should
        apply detection and adaptation of intrinsic AtMost1 constraints, core
        exhaustion, and core reduction. Also, unsatisfiable cores can be
        trimmed if the ``trim`` parameter is set to a non-zero integer. The
        default SAT solver to use is ``g3`` (see :class:`.SolverNames`).

        Two additional optional parameters ``unsorted`` and ``dcalls`` can be
        used to instruct the tool to enumerate subset-minimal explanations in
        an unsorted fashion, i.e. the minimum-cost ones are not guaranteed to
        go first. For this, :class:`.Hitman` applies LBX-like MCS enumeration
        while ``dcalls`` tells it to apply clause D oracle calls. Another
        optional parameter ``puresat`` can be used to compute minimal hitting
        sets with a pure SAT solver using polarity preferences instead. Its
        value can be either ``False`` or the name of a solver supporting
        *hard* phase setting, i.e. ``'mgh'``, ``'cd15'``, ``'cd19'``,
        ``'cd30'``, or ``'lgl'``. Note that the costs of the hypotheses are
        ignored in both cases.

        Two improvements of Hyper* [1]_ are available. First, a counterexample
        can be reduced by trying to satisfy the hypotheses it falsifies, the
        cheapest ones first. Parameter ``reduce`` sets the ratio of the
        falsified hypotheses to try, from ``0`` (no reduction) to ``1`` (all
        of them, i.e. a minimal correction subset is computed). Second, the
        hitting set enumerator can be bootstrapped with minimal correction
        subsets (MCSes) of the formula :math:`T\\wedge H\\wedge\\neg{M}`,
        enumerated with :class:`.RC2`. Parameter ``bootstrap`` is the number
        of MCSes to compute: ``0`` means no bootstrapping while ``-1`` means
        all of them. The MCSes are *disjoint* unless parameter ``nodisj`` is
        set to ``True``. Finally, verbosity level can be set using the
        ``verbose`` parameter.

        :param formula: theory (hard clauses) and hypotheses (soft clauses)
        :param manifest: manifestations, i.e. a list of literals
        :param solver: SAT oracle name
        :param adapt: detect and adapt intrinsic AtMost1 constraints
        :param bootstrap: number of MCSes to bootstrap the algorithm with
        :param dcalls: apply clause D oracle calls (for unsorted enumeration only)
        :param exhaust: do core exhaustion
        :param minz: do heuristic core reduction
        :param nodisj: do not restrict the MCSes to disjoint ones
        :param puresat: use pure SAT-based hitting set enumeration
        :param reduce: ratio of falsified hypotheses to try when reducing counterexamples
        :param unsorted: apply unsorted explanation enumeration
        :param trim: do core trimming at most this number of times
        :param verbose: verbosity level

        :type formula: :class:`.WCNF`
        :type manifest: list(int)
        :type solver: str
        :type adapt: bool
        :type bootstrap: int
        :type dcalls: bool
        :type exhaust: bool
        :type minz: bool
        :type nodisj: bool
        :type puresat: str
        :type reduce: float
        :type unsorted: bool
        :type trim: int
        :type verbose: int
    """

    def __init__(self, formula, manifest, solver='g3', adapt=False,
            bootstrap=0, dcalls=False, exhaust=False, minz=False, nodisj=False,
            puresat=False, reduce=0, unsorted=False, trim=0, verbose=0):
        """
            Constructor.
        """

        # the oracles
        self.hitman, self.oracle = None, None

        assert not puresat or unsorted, '\'unsorted\' needs to be True for pure SAT mode'

        # verbosity level
        self.verbose = verbose

        # ratio of falsified hypotheses to try to satisfy
        self.reduce = reduce

        # top variable identifier; the second bit only for degenerate
        # manifestations not present in the formula at all
        self.topv = max([formula.nv] + [abs(l) for l in manifest])

        # a unique selector for each hypothesis and the literal to assume
        # in the SAT oracles: a unit hypothesis is assumed directly while
        # the others are relaxed by their selectors
        self.sels, self.smap, self.hypos, self.lits = [], {}, {}, {}
        for cl in formula.soft:
            self.topv += 1
            self.sels.append(self.topv)
            self.smap[self.topv] = len(self.sels)
            self.hypos[self.topv] = cl
            self.lits[self.topv] = cl[0] if len(cl) == 1 else self.topv

        # creating a dictionary of weights
        self.weights = {s: w for s, w in zip(self.sels, formula.wght)}

        # the theory and the relaxed non-unit hypotheses
        self.theory = formula.hard + [self.hypos[s] + [-s] for s in self.sels
                if self.lits[s] == s]

        # SAT oracle computing counterexamples, i.e. models of T /\ S /\ ~M
        self.oracle = Solver(name=solver, bootstrap_with=self.theory +
                [[-l for l in manifest]], use_timer=True)

        # activities making the oracle decide on the hypotheses first
        self.acts = {abs(self.lits[s]): 1.0 for s in self.sels}
        try:
            self.oracle.set_activities(self.acts)
        except NotImplementedError:
            self.acts = None

        # explanations found in the trivial cases (if any)
        self.trivial, self.btime = None, 0.

        if not self.oracle.solve(assumptions=[-s for s in self.sels if self.lits[s] == s]):
            # the theory alone entails the manifestations, and so the
            # empty set is the only explanation, if the theory is consistent
            with Solver(name=solver, bootstrap_with=formula.hard) as oracle:
                self.trivial = [[]] if oracle.solve() else []
        elif self.oracle.solve(assumptions=[self.lits[s] for s in self.sels]):
            # all the hypotheses together do not entail the manifestations
            self.trivial = []
        else:
            # disjoint (or any) MCSes of T /\ H /\ ~M as sets to hit
            to_hit = self._bootstrap(manifest, solver, adapt, exhaust, minz,
                    trim, bootstrap, nodisj) if bootstrap else []

            if self.verbose > 2:
                print('c mcses: {0}'.format(len(to_hit)))

            # any explanation has at least one hypothesis; as the first set
            # to hit, the set of all hypotheses also lets Hitman know them
            to_hit = [self.sels] + to_hit

            if not unsorted:
                # MaxSAT-based hitting set enumerator
                self.hitman = Hitman(bootstrap_with=to_hit,
                        weights=self.weights, solver=solver, htype='sorted',
                        mxs_adapt=adapt, mxs_exhaust=exhaust, mxs_minz=minz,
                        mxs_trim=trim)
            elif not puresat:
                # MCS-based hitting set enumerator
                self.hitman = Hitman(bootstrap_with=to_hit,
                        weights=self.weights, solver=solver, htype='lbx',
                        mcs_usecld=dcalls)
            else:
                # pure SAT-based hitting set enumerator with preferred phases
                self.hitman = Hitman(bootstrap_with=to_hit,
                        weights=self.weights, solver=puresat, htype='sat')

            # hitting sets are computed subject to T /\ M /\ H', where
            # unit hypotheses are also relaxed (a selector must not be
            # forced by T /\ M); the variables of these clauses are not
            # hitting set objects
            atom = lambda l: Atom(abs(l), sign=l > 0)
            for cl in self.theory + [self.hypos[s] + [-s] for s in self.sels
                    if self.lits[s] != s] + [[l] for l in manifest]:
                self.hitman.add_hard([atom(l) for l in cl], no_obj=True)

    def __del__(self):
        """
            Destructor.
        """

        self.delete()

    def __enter__(self):
        """
            'with' constructor.
        """

        return self

    def __exit__(self, exc_type, exc_value, traceback):
        """
            'with' destructor.
        """

        self.delete()

    def delete(self):
        """
            Explicit destructor of the internal hitting set and SAT oracles.
        """

        if self.hitman:
            self.hitman.delete()
            self.hitman = None

        if self.oracle:
            self.oracle.delete()
            self.oracle = None

    def _bootstrap(self, manifest, solver, adapt, exhaust, minz, trim, limit, nodisj):
        """
            Enumerate minimal correction subsets (MCSes) of the formula
            :math:`T\\wedge H\\wedge\\neg{M}`, which will be later used to
            bootstrap the hitting set enumerator. At most ``limit`` MCSes are
            computed (all of them if ``limit`` is negative). Unless ``nodisj``
            is ``True``, the MCSes are disjoint.

            The other input parameters, namely, ``solver``, ``adapt``,
            ``exhaust``, ``minz``, and ``trim`` - represent the options for
            the :class:`.RC2` solver used for MCS enumeration.

            :param manifest: manifestations
            :param solver: SAT solver name
            :param adapt: detect and adapt AtMost1 constraints
            :param exhaust: exhaust unsatisfiable cores
            :param minz: apply heuristic core minimization
            :param trim: trim unsatisfiable cores at most this number of times
            :param limit: number of MCSes to compute
            :param nodisj: do not restrict the MCSes to disjoint ones

            :type manifest: list(int)
            :type solver: str
            :type adapt: bool
            :type exhaust: bool
            :type minz: bool
            :type trim: int
            :type limit: int
            :type nodisj: bool

            :rtype: list(list(int))
        """

        # T /\ H /\ ~M, all the hypotheses being equally important
        formula = WCNF()
        formula.extend(self.theory + [[-l for l in manifest]])
        formula.extend([[self.lits[s]] for s in self.sels], weights=[1] * len(self.sels))

        mcses = []
        with RC2(formula, solver=solver, adapt=adapt, exhaust=exhaust,
                minz=minz, trim=trim, verbose=0) as oracle:

            while len(mcses) != limit:
                model = oracle.compute()

                if model is None:
                    # no more MCSes
                    break

                # the hypotheses falsified by the model form an MCS
                mcs = [s for s in self.sels if model[abs(self.lits[s]) - 1] == -self.lits[s]]
                mcses.append(mcs)

                if self.verbose > 3:
                    print('c mcs: {0} 0'.format(' '.join([str(self.smap[s]) for s in mcs])))

                if nodisj:
                    # blocking this MCS only
                    oracle.add_clause([self.lits[s] for s in mcs])
                else:
                    # next time, all these hypotheses will be satisfied
                    for s in mcs:
                        oracle.add_clause([self.lits[s]])

            # RC2 will be destroyed next; let's keep the oracle time
            self.btime = oracle.oracle_time()

        return mcses

    def _falsified(self, s, model):
        """
            Check if a given model falsifies the hypothesis of selector ``s``.

            :param s: selector of a hypothesis
            :param model: a model of the SAT oracle

            :type s: int
            :type model: list(int)

            :rtype: bool
        """

        # a true selector (or literal) means a satisfied hypothesis
        lit = self.lits[s]
        if model[abs(lit) - 1] == lit:
            return False

        # otherwise, checking the hypothesis itself
        return all(model[abs(l) - 1] != l for l in self.hypos[s])

    def _reduce(self, coex, model):
        """
            Reduce a counterexample, i.e. a set of hypotheses falsified by a
            model of :math:`T\\wedge S\\wedge\\neg{M}`, by trying to satisfy
            them one by one, the cheapest ones first. Only a ``self.reduce``
            fraction of them is tried while the other ones are kept if they
            are still falsified.

            :param coex: counterexample, i.e. selectors of the falsified hypotheses
            :param model: the model falsifying them

            :type coex: list(int)
            :type model: list(int)

            :rtype: list(int)
        """

        # the hypotheses to try, the cheapest ones first
        coex = sorted(coex, key=lambda s: self.weights[s])
        ntry = int(len(coex) * self.reduce)

        # hypotheses satisfied so far
        ss = [s for s in self.sels if not self._falsified(s, model)]

        reduced = []
        for i, s in enumerate(coex):
            if not self._falsified(s, model):
                # satisfied by a newer model
                ss.append(s)
            elif i >= ntry:
                # not to be tried
                reduced.append(s)
            elif self.oracle.solve(assumptions=[self.lits[t] for t in ss + [s]]):
                # satisfiable together with the others
                model = self.oracle.get_model()
                ss.append(s)
            else:
                # must be falsified
                reduced.append(s)

        return reduced

    def compute(self):
        """
            This method implements the main loop of Hyper. It computes a
            minimum-cost explanation (or a subset-minimal one if unsorted
            enumeration is used), which is then blocked so that the next
            call computes the next one. The explanation is returned as a list
            of integers, each representing a hypothesis, i.e. an index of the
            soft clause of the input formula. If there are no (more)
            explanations, the method returns ``None``.

            :rtype: list(int)
        """

        if self.trivial is not None:
            # the theory alone entails the manifestations
            # or all the hypotheses together do not entail them
            if self.trivial:
                self.cost = 0
                return self.trivial.pop()

            return None

        while True:
            # computing a new minimum-cost (or minimal) hitting set
            hs = self.hitman.get()

            if hs is None:
                # no more hitting sets exist
                break

            # keeping the selectors only
            hs = [s for s in hs if s in self.weights]

            if self.verbose > 3:
                print('c cand: {0} 0'.format(' '.join([str(self.smap[s]) for s in hs])))

            # preferring to satisfy all the other hypotheses
            # and deciding on them first (if supported)
            self.oracle.set_phases([self.lits[s] for s in self.sels])
            if self.acts:
                self.oracle.set_activities(self.acts)

            if not self.oracle.solve(assumptions=[self.lits[s] for s in hs]):
                # T /\ S entails M, i.e. S is an explanation;
                # therefore, blocking it and returning
                self.hitman.block(hs)
                self.cost = sum(map(lambda s: self.weights[s], hs))

                return sorted(map(lambda s: self.smap[s], hs))

            # a counterexample, i.e. the hypotheses falsified by a model;
            # one of them is to be included in any explanation
            model = self.oracle.get_model()
            coex = [s for s in self.sels if self._falsified(s, model)]

            if self.reduce:
                coex = self._reduce(coex, model)

            if self.verbose > 3:
                print('c coex: {0} 0'.format(' '.join([str(self.smap[s]) for s in coex])))

            # hitting the counterexample next time
            self.hitman.hit(coex)

    def enumerate(self):
        """
            This is generator method iterating through explanations and
            enumerating them in the order of their cost (unless unsorted
            enumeration is used) until there are no more explanations, or a
            user decides to stop the process. Note that only subset-minimal
            explanations are reported.

            :rtype: list(int)
        """

        done = False

        while not done:
            expl = self.compute()

            if expl != None:
                yield expl
            else:
                done = True

    def oracle_time(self):
        """
            This method computes and returns the total SAT solving time
            involved.

            :rtype: float
        """

        hitman_time = self.hitman.oracle_time() if self.hitman else 0.
        return self.btime + hitman_time + self.oracle.time_accum()


#
#==============================================================================
def parse_options():
    """
        Parses command-line options.
    """

    try:
        opts, args = getopt.getopt(sys.argv[1:], 'ab:de:hmnp:r:s:t:uvx',
                                   ['adapt', 'bootstrap=', 'dcalls', 'enum=',
                                    'exhaust', 'help', 'minimize', 'no-disj',
                                    'puresat=', 'reduce=', 'solver=',
                                    'unsorted', 'trim=', 'verbose'])
    except getopt.GetoptError as err:
        sys.stderr.write(str(err).capitalize() + '\n')
        usage()
        sys.exit(1)

    adapt = False
    bootstrap = 0
    dcalls = False
    exhaust = False
    minz = False
    no_disj = False
    to_enum = 1
    solver = 'g3'
    puresat = False
    reduce = 0
    unsorted = False
    trim = 0
    verbose = 1

    for opt, arg in opts:
        if opt in ('-a', '--adapt'):
            adapt = True
        elif opt in ('-b', '--bootstrap'):
            bootstrap = str(arg)
            bootstrap = -1 if bootstrap == 'all' else int(bootstrap)
            assert bootstrap >= -1, 'Wrong number of MCSes {0}'.format(bootstrap)
        elif opt in ('-d', '--dcalls'):
            dcalls = True
        elif opt in ('-e', '--enum'):
            to_enum = str(arg)
            to_enum = -1 if to_enum == 'all' else int(to_enum)
            assert to_enum == -1 or to_enum > 0, 'Wrong number of explanations {0}'.format(to_enum)
        elif opt in ('-h', '--help'):
            usage()
            sys.exit(0)
        elif opt in ('-m', '--minimize'):
            minz = True
        elif opt in ('-n', '--no-disj'):
            no_disj = True
        elif opt in ('-p', '--puresat'):
            puresat = str(arg)
        elif opt in ('-r', '--reduce'):
            reduce = float(arg)
            assert 0 <= reduce <= 1, 'Wrong reduction ratio {0}'.format(reduce)
        elif opt in ('-s', '--solver'):
            solver = str(arg)
        elif opt in ('-u', '--unsorted'):
            unsorted = True
        elif opt in ('-t', '--trim'):
            trim = int(arg)
        elif opt in ('-v', '--verbose'):
            verbose += 1
        elif opt in ('-x', '--exhaust'):
            exhaust = True
        else:
            assert False, 'Unhandled option: {0} {1}'.format(opt, arg)

    return adapt, bootstrap, dcalls, exhaust, minz, no_disj, to_enum, \
            puresat, reduce, solver, unsorted, trim, verbose, args


#
#==============================================================================
def usage():
    """
        Prints help message.
    """

    print('Usage:', os.path.basename(sys.argv[0]), '[options] file')
    print('Options:')
    print('        -a, --adapt               Try to adapt (simplify) input formula')
    print('        -b, --bootstrap=<string>  Bootstrap with this many MCSes')
    print('                                  Available values: [0 .. INT_MAX], -1 or all (default = 0)')
    print('        -d, --dcalls              Apply clause D calls (in unsorted enumeration only)')
    print('        -e, --enum=<string>       Enumerate top-k explanations')
    print('                                  Available values: [1 .. INT_MAX], -1 or all (default: 1)')
    print('        -h, --help                Show this message')
    print('        -m, --minimize            Use a heuristic unsatisfiable core minimizer')
    print('        -n, --no-disj             Bootstrap with any MCSes (not disjoint only)')
    print('        -p, --puresat=<string>    Use a pure SAT-based hitting set enumerator')
    print('                                  Available values: cd15, cd19, cd30, lgl, mgh (default = mgh)')
    print('                                  Requires: unsorted mode, i.e. \'-u\'')
    print('        -r, --reduce=<float>      Ratio of falsified hypotheses to try when reducing counterexamples')
    print('                                  Available values: [0 .. 1] (default = 0)')
    print('        -s, --solver              SAT solver to use')
    print('                                  Available values: cd15, cd19, g3, g4, lgl, mcb, mcm, mpl, m22, mc, mgh (default = g3)')
    print('        -t, --trim=<int>          How many times to trim unsatisfiable cores')
    print('                                  Available values: [0 .. INT_MAX] (default = 0)')
    print('        -u, --unsorted            Enumerate explanations in an unsorted way')
    print('        -v, --verbose             Be verbose')
    print('        -x, --exhaust             Exhaust new unsatisfiable cores')


#
#==============================================================================
if __name__ == '__main__':
    adapt, bootstrap, dcalls, exhaust, minz, no_disj, to_enum, puresat, \
            reduce, solver, unsorted, trim, verbose, files = parse_options()

    if files:
        # reading an abduction problem in the extended WCNF format,
        # where the manifestations are listed in a line starting with 'm'
        assert re.search(r'\.(abd|wcnf)(\.(gz|bz2|lzma|xz|zst))?$', files[0]), 'Unknown input file extension'
        formula = WCNF(from_file=files[0], comment_lead=['c', 'm'])

        manifest = []
        for line in formula.comments:
            if line.startswith('m'):
                manifest = [int(l) for l in line.split()[1:-1]]

        # creating an object of Hyper
        with Hyper(formula, manifest, solver=solver, adapt=adapt,
                   bootstrap=bootstrap, dcalls=dcalls, exhaust=exhaust,
                   minz=minz, nodisj=no_disj, puresat=puresat, reduce=reduce,
                   unsorted=unsorted, trim=trim, verbose=verbose) as hyper:

            # iterating over the necessary number of explanations
            nexpl = 0
            for expl in hyper.enumerate():
                if nexpl == 0:
                    print('s {0} FOUND'.format('SOLUTION' if unsorted else 'OPTIMUM'))

                # reporting the current solution
                print('o {0}'.format(hyper.cost))
                print('v', ' '.join([str(h) for h in expl] + ['0']))

                # checking if we are done
                nexpl += 1
                if nexpl == to_enum:
                    break

            if nexpl == 0:
                print('s NO SOLUTION')

            # reporting the total oracle time
            if verbose > 1:
                print('c oracle time: {0:.4f}'.format(hyper.oracle_time()))
