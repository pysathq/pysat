#!/usr/bin/env python
#-*- coding:utf-8 -*-
##
## vector.py
##
##  Created on: Nov 21, 2026
##      Author: Ali Keramatipour
##      E-mail: alikeramatipour@gmail.com
##

"""
    ===============
    List of classes
    ===============

    .. autosummary::
        :nosignatures:

        VecEnc
        MatEnc

    ==================
    Module description
    ==================

    This module provides CNF encodings of constraints over *vectors* of
    Boolean literals, i.e. ordered lists of literals such as ``[1, -2, 3]``,
    and over *matrices* of literals, i.e. lists of rows of equal length such
    as ``[[1, 2], [3, 4]]``.
    Similarly to :mod:`pysat.card` and :mod:`pysat.pb`, each encoding takes
    the literals of a constraint and returns a CNF formula, which can be
    added to a SAT solver or combined with other formulas.

    A constraint over vectors concerns the *truth values* of the literals
    under an assignment, not their integer identifiers. For instance, the
    vector ``[1, -2]`` takes the value :math:`(1, 1)` under the assignment
    :math:`\\{x_1 = 1, x_2 = 0\\}`.

    The module supports *lexicographic ordering* constraints over vectors.
    Given vectors :math:`a = (a_1, \\ldots, a_n)` and
    :math:`b = (b_1, \\ldots, b_m)`, vector :math:`a` is lexicographically
    smaller than :math:`b`, written :math:`a <_{lex} b`, if either
    :math:`a_k = 0` and :math:`b_k = 1` at the first position :math:`k`
    where the two vectors differ, or :math:`a` is a proper prefix of
    :math:`b`. The first position is thus the most significant one, and the
    order is the same as the one Python uses for tuples of Booleans. As
    usual, :math:`a \\leq_{lex} b` means that :math:`a <_{lex} b` or
    :math:`a = b`. Lexicographic ordering constraints are widely used for
    *symmetry breaking*, e.g. to order interchangeable rows of a matrix of
    variables.

    The module also supports bounds on two *counts* over the positions of
    vectors :math:`a` and :math:`b` of the same length. Their *Hamming
    distance* is the number of positions :math:`i` where
    :math:`a_i \\neq b_i`, and their *intersection size* is the number of
    positions where :math:`a_i = b_i = 1`. For instance, the intersection
    size of two rows of the adjacency matrix of a graph is the number of
    common neighbours of the two vertices. Finally, :math:`a` and :math:`b`
    are *disjoint* if their intersection size is 0, and :math:`a` is a
    *subset* of :math:`b` if :math:`b_i = 1` wherever :math:`a_i = 1`.

    For matrices, the module can order the rows, the columns, or both
    lexicographically, and can encode the Boolean product
    :math:`A \\circ B` of two matrices.

    The encodings over vectors are provided by class :class:`.VecEnc`, and
    those over matrices by class :class:`.MatEnc`.

    ==============
    Module details
    ==============
"""

#
#==============================================================================
import numbers
from pysat.card import CardEnc
from pysat.formula import CNF, IDPool


#
#==============================================================================
class VecEnc(object):
    """
        This abstract class is responsible for the creation of constraints
        over vectors of literals encoded to a CNF formula. The class has two
        *class methods* for creating lexicographic ordering constraints:
        :meth:`lex_leq` for :math:`a \\leq_{lex} b` and :meth:`lex_lt` for
        :math:`a <_{lex} b`. Two more, :meth:`hamming` and :meth:`overlap`,
        bound counts over the positions of two vectors, :meth:`disjoint`
        forbids any position where both are true, and :meth:`subset` requires
        the second vector to be true wherever the first one is. Given two lists
        of literals, each of these methods returns an object of class
        :class:`pysat.formula.CNF` representing the resulting CNF formula.

        Since the class is abstract, there is no need to create an object of
        it. Instead, the methods should be called directly as class methods,
        e.g. ``VecEnc.lex_leq(a, b)`` or ``VecEnc.lex_lt(a, b)``.

        Both lexicographic encodings introduce a helper variable for each
        position of the shorter vector but the last one, which is forced to
        be true whenever the vectors are equal up to that position, and at
        most three clauses per position. All helper variables are numbered
        above ``top_id``, or above the largest variable of the vectors if
        that one is larger.
        Instead of ``top_id``, one may want to use a pool of variable
        identifiers ``vpool``, which is automatically updated during the
        method call and whose occupied ranges are skipped. Note that
        parameters ``top_id`` and ``vpool`` **cannot** be specified
        *simultaneously*. In both cases, the ``nv`` attribute of the
        resulting formula is the largest variable identifier used so far.
        An example usage is the following:

        .. code-block:: python

            >>> from pysat.formula import IDPool
            >>> from pysat.vector import VecEnc
            >>> vpool = IDPool(occupied=[[5, 10]])
            >>> cnf = VecEnc.lex_leq([1, 2], [3, 4], vpool=vpool)
            >>> print(cnf.clauses)
            [[-1, 3], [-1, 11], [3, 11], [-11, -2, 4]]
            >>> print(cnf.nv, vpool.top)
            11 11
    """

    @classmethod
    def lex_leq(cls, a, b, top_id=None, vpool=None):
        """
            This method can be used for creating a CNF encoding of a
            lexicographic ordering constraint, i.e. of
            :math:`a \\leq_{lex} b`, where :math:`a` and :math:`b` are
            vectors of literals. The vectors may have different lengths (see
            the module description for how such vectors are ordered). Equal
            vectors satisfy the constraint. The helper variables of the
            encoding are numbered as described in :class:`VecEnc`.

            :param a: the left-hand side vector of literals.
            :param b: the right-hand side vector of literals.
            :param top_id: top variable identifier used so far.
            :param vpool: variable pool for counting the number of variables.

            :type a: iterable(int)
            :type b: iterable(int)
            :type top_id: integer or None
            :type vpool: :class:`.IDPool`

            :raises ValueError: if a vector contains something other than a
                non-zero integer, e.g. ``0`` or ``True``.

            :rtype: :class:`pysat.formula.CNF`

            Example:

            .. code-block:: python

                >>> from pysat.vector import VecEnc
                >>> cnf = VecEnc.lex_leq([1, 2], [3, 4])
                >>> print(cnf.clauses)
                [[-1, 3], [-1, 5], [3, 5], [-5, -2, 4]]
                >>> print(cnf.nv)
                5
        """

        return cls._encode(a, b, False, top_id, vpool)

    @classmethod
    def lex_lt(cls, a, b, top_id=None, vpool=None):
        """
            This method can be used for creating a CNF encoding of a strict
            lexicographic ordering constraint, i.e. of
            :math:`a <_{lex} b`, where :math:`a` and :math:`b` are vectors
            of literals. The vectors may have different lengths (see the
            module description for how such vectors are ordered). Equal
            vectors do not satisfy the constraint. The helper variables of
            the encoding are numbered as described in :class:`VecEnc`.

            :param a: the left-hand side vector of literals.
            :param b: the right-hand side vector of literals.
            :param top_id: top variable identifier used so far.
            :param vpool: variable pool for counting the number of variables.

            :type a: iterable(int)
            :type b: iterable(int)
            :type top_id: integer or None
            :type vpool: :class:`.IDPool`

            :raises ValueError: if a vector contains something other than a
                non-zero integer, e.g. ``0`` or ``True``.

            :rtype: :class:`pysat.formula.CNF`

            Example:

            .. code-block:: python

                >>> from pysat.vector import VecEnc
                >>> cnf = VecEnc.lex_lt([1, 2], [3, 4])
                >>> print(cnf.clauses)
                [[-1, 3], [-1, 5], [3, 5], [-5, -2], [-5, 4]]
                >>> print(cnf.nv)
                5
        """

        return cls._encode(a, b, True, top_id, vpool)

    @classmethod
    def _check_vectors(cls, vectors):
        """
            A helper function to check that the given vectors contain only
            literals and to return them as new lists of plain integers. The
            caller's vectors are never modified. Any number of vectors can
            be given, e.g. the rows of a matrix.

            :param vectors: the vectors of literals of the constraint.
            :type vectors: iterable(iterable(int))

            :raises ValueError: if a vector contains something other than a
                non-zero integer, e.g. ``0`` or ``True``.

            :rtype: list(list(int))
        """

        # accept any iterables, e.g. tuples or numpy arrays, and work on new
        # lists, so that the caller's vectors are never modified
        vectors = [list(vec) for vec in vectors]

        for vec in vectors:
            for lit in vec:
                # bool is a subclass of int, but True is not literal 1
                integral = isinstance(lit, numbers.Integral)
                if not integral or isinstance(lit, bool) or lit == 0:
                    raise ValueError('Not a literal: {0!r}'.format(lit))

        # integers of other types, e.g. from numpy, become plain ints
        return [[int(lit) for lit in vec] for vec in vectors]

    @classmethod
    def _setup_pool(cls, vectors, top_id, vpool):
        """
            A helper function to set up the variable pool to be used, e.g.
            for helper literals. If no pool is given, a new one is created,
            which starts right above ``top_id``. The pool is moved above
            the largest variable of the vectors, so that ``vpool.id()``
            returns free identifiers.

            :param vectors: the vectors of literals of the constraint.
            :param top_id: top variable identifier used so far.
            :param vpool: variable pool for counting the number of variables.

            :type vectors: list(list(int))
            :type top_id: integer or None
            :type vpool: :class:`.IDPool`

            :rtype: :class:`.IDPool`
        """

        assert not top_id or not vpool, (
            'Use either a top id or a pool of variables but not both.')

        if not vpool:
            vpool = IDPool(start_from=(top_id or 0) + 1)

        variables = [abs(lit) for vec in vectors for lit in vec]
        vpool.top = max([vpool.top] + variables)

        return vpool

    @classmethod
    def _setup_bounded_pair(cls, a, b, lower, upper, top_id, vpool):
        """
            A helper function for constraints that bound a count over the
            positions of two vectors of the same length, e.g.
            :meth:`hamming`, :meth:`overlap` and :meth:`disjoint`. It checks
            that a bound is given, checks the vectors, their lengths and the
            bounds, and then sets up the pool. A given pool is left unchanged
            if a check fails. Bounds that always hold, i.e. ``lower <= 0``
            or ``upper >= len(a)``, are returned as ``None``.

            :param a: the left-hand side vector of literals.
            :param b: the right-hand side vector of literals.
            :param lower: the lower bound on the count, or ``None``.
            :param upper: the upper bound on the count, or ``None``.
            :param top_id: top variable identifier used so far.
            :param vpool: variable pool for counting the number of variables.

            :type a: iterable(int)
            :type b: iterable(int)
            :type lower: integer or None
            :type upper: integer or None
            :type top_id: integer or None
            :type vpool: :class:`.IDPool`

            :raises ValueError: if a vector contains something other than a
                non-zero integer, if the vectors have different lengths, or
                if a bound is out of range or inverted.

            :rtype: tuple(list(int), list(int), int or None, int or None,
                :class:`.IDPool`)
        """

        assert lower is not None or upper is not None, (
            'You need to define a lower or an upper bound.')

        a, b = cls._check_vectors([a, b])

        if len(a) != len(b):
            message = 'Vectors must have the same length: {0} and {1}'
            raise ValueError(message.format(len(a), len(b)))

        # as in CardEnc, bounds out of range are an error, and so are
        # inverted ones
        if lower is not None and lower > len(a):
            message = 'Lower bound {0} is larger than the vector length {1}'
            raise ValueError(message.format(lower, len(a)))

        if upper is not None and upper < 0:
            raise ValueError('Negative upper bound: {0}'.format(upper))

        if lower is not None and upper is not None and lower > upper:
            message = 'Lower bound {0} is larger than upper bound {1}'
            raise ValueError(message.format(lower, upper))

        # the count is between 0 and len(a), so a lower bound of at most 0
        # and an upper bound of at least len(a) always hold
        if lower is not None and lower <= 0:
            lower = None

        if upper is not None and upper >= len(a):
            upper = None

        vpool = cls._setup_pool([a, b], top_id, vpool)

        return a, b, lower, upper, vpool

    @classmethod
    def _bound_count(cls, x, if_clauses, only_if_clauses, lower, upper,
                     vpool):
        """
            A helper function for :meth:`hamming` and :meth:`overlap`, which
            bounds the number of true helper variables ``x``. Each ``x[i]``
            stands for "position ``i`` counts": ``if_clauses`` force it to be
            true if the position counts, and ``only_if_clauses`` allow it to be
            true only if the position counts. An upper bound needs only the
            former, because a true ``x[i]`` at a position that doesn't count
            only makes the bound harder to meet. Likewise, a lower bound needs
            only the latter. Each bound thus adds just the clauses it needs.
            Bounds that always hold are expected to be ``None`` here.

            :param x: the helper variables, one for each position.
            :param if_clauses: the clauses forcing ``x[i]`` to be true if
                position ``i`` counts.
            :param only_if_clauses: the clauses allowing ``x[i]`` to be true
                only if position ``i`` counts.
            :param lower: the lower bound on the count, or ``None``.
            :param upper: the upper bound on the count, or ``None``.
            :param vpool: variable pool for counting the number of variables.

            :type x: list(int)
            :type if_clauses: list(list(int))
            :type only_if_clauses: list(list(int))
            :type lower: integer or None
            :type upper: integer or None
            :type vpool: :class:`.IDPool`

            :rtype: :class:`pysat.formula.CNF`
        """

        clauses = []

        if upper is not None:
            clauses += if_clauses
            clauses += CardEnc.atmost(x, bound=upper, vpool=vpool).clauses

        if lower is not None:
            clauses += only_if_clauses
            clauses += CardEnc.atleast(x, bound=lower, vpool=vpool).clauses

        cnf = CNF(from_clauses=clauses)
        cnf.nv = vpool.top  # the largest variable used so far

        return cnf

    @classmethod
    def _encode(cls, a, b, strict, top_id, vpool):
        """
            This is the method that implements both :meth:`lex_leq` and
            :meth:`lex_lt`. Although the method can be invoked directly, a
            user is expected to call one of these two methods instead.

            :param a: the left-hand side vector of literals.
            :param b: the right-hand side vector of literals.
            :param strict: whether ``a`` must be strictly smaller than ``b``.
            :param top_id: top variable identifier used so far.
            :param vpool: variable pool for counting the number of variables.

            :type a: list(int)
            :type b: list(int)
            :type strict: bool
            :type top_id: integer or None
            :type vpool: :class:`.IDPool`

            :raises ValueError: if a vector contains something other than a
                non-zero integer, e.g. ``0`` or ``True``.

            :rtype: :class:`pysat.formula.CNF`
        """

        a, b = cls._check_vectors([a, b])
        vpool = cls._setup_pool([a, b], top_id, vpool)

        # positions are compared up to the end of the shorter vector
        size = min(len(a), len(b))

        # if a is longer and starts with b, then a is larger, so the common
        # part of a must be strictly smaller; if a is shorter, an equal
        # common part is enough
        if len(a) != len(b):
            strict = len(a) > len(b)

        e = [vpool.id() for _ in range(size - 1)]

        clauses = cls._build_clauses(a[:size], b[:size], e, strict)

        cnf = CNF(from_clauses=clauses)
        cnf.nv = vpool.top  # the largest variable used so far

        return cnf

    @classmethod
    def _build_clauses(cls, a, b, e, strict=False):
        """
            Create the clauses of :math:`a \\leq_{lex} b`, or of
            :math:`a <_{lex} b` if ``strict`` is true, for two vectors of the
            same length. Helper variable ``e[i]`` is forced to be true
            whenever ``a`` and ``b`` are equal on positions ``0`` to ``i``.
            There is no helper variable for the last position.

            :param a: the left-hand side vector of literals.
            :param b: the right-hand side vector of literals.
            :param e: the helper variables, one fewer than the positions.
            :param strict: whether ``a`` must be strictly smaller than ``b``.

            :type a: list(int)
            :type b: list(int)
            :type e: list(int)
            :type strict: bool

            :rtype: list(list(int))
        """

        if not a:
            # empty vectors are equal: a non-strict comparison always holds,
            # and a strict one never does (an empty clause is unsatisfiable)
            return [[]] if strict else []

        clauses = []
        last = len(a) - 1

        for i in range(len(a)):
            # clauses only apply if all previous positions are equal
            prefix = [-e[i - 1]] if i > 0 else []

            if i < last:
                clauses += [prefix + [-a[i], b[i]],
                            prefix + [-a[i], e[i]],
                            prefix + [b[i], e[i]]]
            elif strict:
                # a[i] must be false and b[i] must be true
                clauses += [prefix + [-a[i]],
                            prefix + [b[i]]]
            else:
                # a[i] must not be larger than b[i]
                clauses.append(prefix + [-a[i], b[i]])

        return clauses

    @classmethod
    def hamming(cls, a, b, lower=None, upper=None, top_id=None, vpool=None):
        """
            This method can be used for creating a CNF encoding of bounds on
            the *Hamming distance* between two vectors of literals :math:`a`
            and :math:`b` of the same length, i.e. on the number of
            positions :math:`i` where :math:`a_i \\neq b_i`. Both bounds are
            inclusive: the distance must be at least ``lower`` and at most
            ``upper``, so equal bounds ask for exactly that distance. Either
            bound can be left out, but not both.

            The encoding introduces a helper variable for each position,
            which is linked to whether the vectors differ there, and bounds
            the number of true helper variables with
            :class:`pysat.card.CardEnc`. A bound that always holds, i.e.
            ``lower <= 0`` or ``upper >= len(a)``, adds no clauses, and if
            both bounds always hold, no helper variables are created
            either. The helper variables of the encoding are numbered as
            described in :class:`VecEnc`.

            :param a: the left-hand side vector of literals.
            :param b: the right-hand side vector of literals.
            :param lower: the smallest allowed distance, or ``None``.
            :param upper: the largest allowed distance, or ``None``.
            :param top_id: top variable identifier used so far.
            :param vpool: variable pool for counting the number of variables.

            :type a: iterable(int)
            :type b: iterable(int)
            :type lower: integer or None
            :type upper: integer or None
            :type top_id: integer or None
            :type vpool: :class:`.IDPool`

            :raises ValueError: if a vector contains something other than a
                non-zero integer, if the vectors have different lengths, or
                if a bound is out of range or inverted, i.e. ``lower`` is
                larger than ``len(a)`` or than ``upper``, or ``upper`` is
                negative.

            :rtype: :class:`pysat.formula.CNF`

            Example:

            .. code-block:: python

                >>> from pysat.solvers import Solver
                >>> from pysat.vector import VecEnc
                >>> cnf = VecEnc.hamming([1, 2], [3, 4], upper=1)
                >>> with Solver(bootstrap_with=cnf) as solver:
                ...     # (1, 1) and (0, 0) differ in two positions
                ...     print(solver.solve(assumptions=[1, 2, -3, -4]))
                ...     # (1, 1) and (1, 0) differ in one position
                ...     print(solver.solve(assumptions=[1, 2, 3, -4]))
                False
                True
        """

        a, b, lower, upper, vpool = cls._setup_bounded_pair(
            a, b, lower, upper, top_id, vpool)

        # no helper variables are needed if both bounds always hold
        size = len(a) if lower is not None or upper is not None else 0

        # x[i] stands for "a[i] and b[i] differ": if_differ makes it true if
        # they do, and only_if_differ makes it true only if they do
        x = [vpool.id() for _ in range(size)]
        if_differ, only_if_differ = [], []

        for ai, bi, xi in zip(a, b, x):
            if_differ += [[-ai, bi, xi], [ai, -bi, xi]]
            only_if_differ += [[ai, bi, -xi], [-ai, -bi, -xi]]

        return cls._bound_count(
            x, if_differ, only_if_differ, lower, upper, vpool)

    @classmethod
    def overlap(cls, a, b, lower=None, upper=None, top_id=None, vpool=None):
        """
            This method can be used for creating a CNF encoding of bounds on
            the *intersection size* of two vectors of literals :math:`a` and
            :math:`b` of the same length, i.e. on the number of positions
            :math:`i` where :math:`a_i = b_i = 1`. For instance, if the
            vectors are the rows of two vertices in the adjacency matrix of
            a graph, this is the number of their common neighbours. Both
            bounds are inclusive: the size must be at least ``lower`` and at
            most ``upper``, so equal bounds ask for exactly that size.
            Either bound can be left out, but not both.

            The encoding introduces a helper variable for each position,
            which is linked to whether both vectors are true there, and
            bounds the number of true helper variables with
            :class:`pysat.card.CardEnc`. A bound that always holds, i.e.
            ``lower <= 0`` or ``upper >= len(a)``, adds no clauses, and if
            both bounds always hold, no helper variables are created
            either. The helper variables of the encoding are numbered as
            described in :class:`VecEnc`.

            :param a: the left-hand side vector of literals.
            :param b: the right-hand side vector of literals.
            :param lower: the smallest allowed size, or ``None``.
            :param upper: the largest allowed size, or ``None``.
            :param top_id: top variable identifier used so far.
            :param vpool: variable pool for counting the number of variables.

            :type a: iterable(int)
            :type b: iterable(int)
            :type lower: integer or None
            :type upper: integer or None
            :type top_id: integer or None
            :type vpool: :class:`.IDPool`

            :raises ValueError: if a vector contains something other than a
                non-zero integer, if the vectors have different lengths, or
                if a bound is out of range or inverted, i.e. ``lower`` is
                larger than ``len(a)`` or than ``upper``, or ``upper`` is
                negative.

            :rtype: :class:`pysat.formula.CNF`

            Example:

            .. code-block:: python

                >>> from pysat.solvers import Solver
                >>> from pysat.vector import VecEnc
                >>> cnf = VecEnc.overlap([1, 2], [3, 4], lower=1)
                >>> with Solver(bootstrap_with=cnf) as solver:
                ...     # (1, 0) and (0, 1) are both true in no position
                ...     print(solver.solve(assumptions=[1, -2, -3, 4]))
                ...     # (1, 1) and (1, 0) are both true in one position
                ...     print(solver.solve(assumptions=[1, 2, 3, -4]))
                False
                True
        """

        a, b, lower, upper, vpool = cls._setup_bounded_pair(
            a, b, lower, upper, top_id, vpool)

        # no helper variables are needed if both bounds always hold
        size = len(a) if lower is not None or upper is not None else 0

        # x[i] stands for "a[i] and b[i] are both true": if_both makes it
        # true if they are, and only_if_both makes it true only if they are
        x = [vpool.id() for _ in range(size)]
        if_both, only_if_both = [], []

        for ai, bi, xi in zip(a, b, x):
            if_both.append([-ai, -bi, xi])
            only_if_both += [[ai, -xi], [bi, -xi]]

        return cls._bound_count(
            x, if_both, only_if_both, lower, upper, vpool)

    @classmethod
    def disjoint(cls, a, b, top_id=None, vpool=None):
        """
            This method can be used for creating a CNF encoding of the
            constraint that two vectors of literals :math:`a` and :math:`b`
            of the same length are *disjoint*, i.e. that there is no
            position :math:`i` where :math:`a_i = b_i = 1`. This is the same
            as ``overlap(a, b, upper=0)``, but the encoding needs no helper
            variables: it has one binary clause
            :math:`\\neg a_i \\vee \\neg b_i` per position. Parameters
            ``top_id`` and ``vpool`` work as described in :class:`VecEnc`,
            and only matter for the ``nv`` attribute of the result.

            :param a: the left-hand side vector of literals.
            :param b: the right-hand side vector of literals.
            :param top_id: top variable identifier used so far.
            :param vpool: variable pool for counting the number of variables.

            :type a: iterable(int)
            :type b: iterable(int)
            :type top_id: integer or None
            :type vpool: :class:`.IDPool`

            :raises ValueError: if a vector contains something other than a
                non-zero integer, or if the vectors have different lengths.

            :rtype: :class:`pysat.formula.CNF`

            Example:

            .. code-block:: python

                >>> from pysat.vector import VecEnc
                >>> cnf = VecEnc.disjoint([1, 2, 3], [4, 5, 6])
                >>> print(cnf.clauses)
                [[-1, -4], [-2, -5], [-3, -6]]
                >>> print(cnf.nv)
                6
        """

        # disjoint means an intersection size of at most 0
        a, b, _, _, vpool = cls._setup_bounded_pair(
            a, b, lower=None, upper=0, top_id=top_id, vpool=vpool)

        # a[i] and b[i] are never both true
        clauses = [[-ai, -bi] for ai, bi in zip(a, b)]

        cnf = CNF(from_clauses=clauses)
        cnf.nv = vpool.top  # the largest variable used so far

        return cnf

    @classmethod
    def subset(cls, a, b, strict=False, top_id=None, vpool=None):
        """
            This method can be used for creating a CNF encoding of the
            constraint that a vector of literals :math:`a` is a *subset* of
            a vector :math:`b` of the same length, i.e. that :math:`b_i = 1`
            at every position :math:`i` where :math:`a_i = 1`. If ``strict``
            is true, :math:`a` must be a *proper* subset of :math:`b`, i.e.
            the vectors must also differ in at least one position.

            The non-strict encoding needs no helper variables: it has one
            binary clause :math:`\\neg a_i \\vee b_i` per position. The
            strict one adds a helper variable :math:`d_i` for each position,
            which can be true only if :math:`a_i = 0` and :math:`b_i = 1`,
            two binary clauses per position, and one clause requiring some
            :math:`d_i` to be true. Since no vector is a proper subset of
            itself, the strict encoding of two empty vectors is an empty
            clause, which is unsatisfiable. The helper variables are
            numbered as described in :class:`VecEnc`.

            :param a: the vector of literals that must be a subset.
            :param b: the vector of literals that must be a superset.
            :param strict: whether ``a`` must be a proper subset of ``b``.
            :param top_id: top variable identifier used so far.
            :param vpool: variable pool for counting the number of variables.

            :type a: iterable(int)
            :type b: iterable(int)
            :type strict: bool
            :type top_id: integer or None
            :type vpool: :class:`.IDPool`

            :raises ValueError: if a vector contains something other than a
                non-zero integer, or if the vectors have different lengths.

            :rtype: :class:`pysat.formula.CNF`

            Example:

            .. code-block:: python

                >>> from pysat.vector import VecEnc
                >>> print(VecEnc.subset([1, 2], [3, 4]).clauses)
                [[-1, 3], [-2, 4]]
                >>> cnf = VecEnc.subset([1, 2], [3, 4], strict=True)
                >>> print(cnf.clauses[2:])
                [[-5, -1], [-5, 3], [-6, -2], [-6, 4], [5, 6]]
                >>> print(cnf.nv)
                6
        """

        a, b = cls._check_vectors([a, b])

        if len(a) != len(b):
            message = 'Vectors must have the same length: {0} and {1}'
            raise ValueError(message.format(len(a), len(b)))

        vpool = cls._setup_pool([a, b], top_id, vpool)

        # b[i] is true wherever a[i] is true
        clauses = [[-ai, bi] for ai, bi in zip(a, b)]

        if strict:
            # d[i] can be true only if a[i] is false and b[i] is true, and
            # some d[i] must be true
            d = [vpool.id() for _ in range(len(a))]

            for ai, bi, di in zip(a, b, d):
                clauses += [[-di, -ai], [-di, bi]]

            clauses.append(d)

        cnf = CNF(from_clauses=clauses)
        cnf.nv = vpool.top  # the largest variable used so far

        return cnf


#
#==============================================================================
class MatEnc(object):
    """
        This abstract class is responsible for the creation of constraints
        over matrices of literals encoded to a CNF formula. A matrix is
        given as a list of rows, each row being a list of literals. The
        methods :meth:`lex_rows`, :meth:`lex_columns` and :meth:`lex2`
        create lexicographic ordering constraints on the rows and columns
        of a matrix, while :meth:`compose` encodes the Boolean product of
        two matrices. The lexicographic constraints can be used for
        symmetry breaking.

        As with :class:`VecEnc`, the methods should be called directly as
        class methods, and either ``top_id`` or ``vpool`` (but not both)
        can be given to control the numbering of helper variables.
    """

    @classmethod
    def lex_rows(cls, A, strict=False, top_id=None, vpool=None):
        """
            Create a CNF encoding of the constraint that the rows of matrix
            ``A`` are in lexicographic order, i.e. each row is
            :math:`\\leq_{lex}` the next one, or :math:`<_{lex}` if
            ``strict`` is true. Each pair of neighbouring rows is encoded
            with :meth:`VecEnc.lex_leq` or :meth:`VecEnc.lex_lt`.

            :param A: the matrix of literals, as a list of rows.
            :param strict: whether the rows must be strictly increasing.
            :param top_id: top variable identifier used so far.
            :param vpool: variable pool for counting the number of variables.

            :type A: list(list(int))
            :type strict: bool
            :type top_id: integer or None
            :type vpool: :class:`.IDPool`

            :raises ValueError: if ``A`` is not a non-empty matrix of
                literals with rows of equal length.

            :rtype: :class:`pysat.formula.CNF`

            Example:

            .. code-block:: python

                >>> from pysat.vector import MatEnc
                >>> print(MatEnc.lex_rows([[1, 2], [3, 4]]).clauses)
                [[-1, 3], [-1, 5], [3, 5], [-5, -2, 4]]
        """

        A, _, _ = cls._check_matrix(A)
        vpool = VecEnc._setup_pool(A, top_id, vpool)
        encode = VecEnc.lex_lt if strict else VecEnc.lex_leq

        cnf = CNF()
        for row, next_row in zip(A, A[1:]):
            cnf.extend(encode(row, next_row, vpool=vpool).clauses)

        cnf.nv = vpool.top  # the largest variable used so far

        return cnf

    @classmethod
    def lex_columns(cls, A, strict=False, top_id=None, vpool=None):
        """
            Create a CNF encoding of the constraint that the columns of
            matrix ``A`` are in lexicographic order. This is
            :meth:`lex_rows` applied to the transpose of ``A``. The
            parameters are the same as for :meth:`lex_rows`.

            :rtype: :class:`pysat.formula.CNF`

            Example:

            .. code-block:: python

                >>> from pysat.vector import MatEnc
                >>> print(MatEnc.lex_columns([[1, 2], [3, 4]]).clauses)
                [[-1, 2], [-1, 5], [2, 5], [-5, -3, 4]]
        """

        A, _, _ = cls._check_matrix(A)

        # the columns of A are the rows of its transpose
        columns = [list(col) for col in zip(*A)]

        return cls.lex_rows(columns, strict, top_id, vpool)

    @classmethod
    def lex2(cls, A, strict=False, top_id=None, vpool=None):
        """
            Create a CNF encoding of the constraint that both the rows and
            the columns of matrix ``A`` are in lexicographic order. The
            parameters are the same as for :meth:`lex_rows`; ``strict``
            applies to both the rows and the columns.

            :rtype: :class:`pysat.formula.CNF`

            Example:

            .. code-block:: python

                >>> from pysat.vector import MatEnc
                >>> cnf = MatEnc.lex2([[1, 2], [3, 4]])
                >>> print(cnf.clauses[:4])  # the rows
                [[-1, 3], [-1, 5], [3, 5], [-5, -2, 4]]
                >>> print(cnf.clauses[4:])  # the columns
                [[-1, 2], [-1, 6], [2, 6], [-6, -3, 4]]
                >>> print(cnf.nv)
                6
        """

        # one shared pool, so that rows and columns get different helpers
        A, _, _ = cls._check_matrix(A)
        vpool = VecEnc._setup_pool(A, top_id, vpool)

        cnf = cls.lex_rows(A, strict, vpool=vpool)
        cnf.extend(cls.lex_columns(A, strict, vpool=vpool).clauses)

        cnf.nv = vpool.top  # the largest variable used so far

        return cnf

    @classmethod
    def compose(cls, A, B, top_id=None, vpool=None):
        """
            Create a CNF encoding of the Boolean product
            :math:`R = A \\circ B` of an :math:`n \\times t` matrix ``A``
            and a :math:`t \\times m` matrix ``B``, i.e. of
            :math:`R_{ij} \\leftrightarrow \\bigvee_k (A_{ik} \\wedge
            B_{kj})`. Each entry of ``R`` is a new variable, which can be
            used in further constraints.

            For each triple :math:`i, j, k`, a helper variable
            :math:`p_{ijk}` is introduced, which can be true only if both
            :math:`A_{ik}` and :math:`B_{kj}` are. The encoding has three
            clauses per triple and one clause per entry of ``R``, requiring
            some :math:`p_{ijk}` to be true whenever :math:`R_{ij}` is.

            :param A: the left-hand side matrix of literals.
            :param B: the right-hand side matrix of literals.
            :param top_id: top variable identifier used so far.
            :param vpool: variable pool for counting the number of variables.

            :type A: list(list(int))
            :type B: list(list(int))
            :type top_id: integer or None
            :type vpool: :class:`.IDPool`

            :raises ValueError: if ``A`` or ``B`` is not a non-empty matrix
                of literals, or if the columns of ``A`` do not match the
                rows of ``B``.

            :returns: the formula and the matrix ``R`` of new variables.
            :rtype: tuple(:class:`pysat.formula.CNF`, list(list(int)))

            Example:

            .. code-block:: python

                >>> from pysat.vector import MatEnc
                >>> cnf, R = MatEnc.compose([[1, 2]], [[3], [4]])
                >>> print(R)
                [[5]]
                >>> print(cnf.clauses[:3])
                [[-6, 1], [-6, 3], [5, -1, -3]]
                >>> print(cnf.clauses[3:])
                [[-7, 2], [-7, 4], [5, -2, -4], [-5, 6, 7]]
        """

        A, n, t = cls._check_matrix(A)
        B, t_b, m = cls._check_matrix(B)

        if t != t_b:
            message = 'Cannot compose a {0}x{1} matrix with a {2}x{3} matrix'
            raise ValueError(message.format(n, t, t_b, m))

        vpool = VecEnc._setup_pool(A + B, top_id, vpool)

        R = [[vpool.id() for _ in range(m)] for _ in range(n)]

        clauses = []
        for i in range(n):
            for j in range(m):
                p = [vpool.id() for _ in range(t)]

                for k in range(t):
                    # p[k] can be true only if A[i][k] and B[k][j] are
                    clauses.append([-p[k], A[i][k]])
                    clauses.append([-p[k], B[k][j]])

                    # A[i][k] and B[k][j] make R[i][j] true
                    clauses.append([R[i][j], -A[i][k], -B[k][j]])

                # R[i][j] needs some p[k] to be true
                clauses.append([-R[i][j]] + p)

        cnf = CNF(from_clauses=clauses)
        cnf.nv = vpool.top  # the largest variable used so far

        return cnf, R

    @classmethod
    def _check_matrix(cls, A):
        """
            A helper function to check that ``A`` is a non-empty matrix of
            literals, i.e. a non-empty list of rows of equal, non-zero
            length. The caller's matrix is never modified.

            :param A: the matrix of literals, as a list of rows.
            :type A: iterable(iterable(int))

            :raises ValueError: if ``A`` is not a non-empty matrix of
                literals with rows of equal length.

            :returns: a copy of ``A`` made of plain integers, and its
                number of rows and columns.
            :rtype: tuple(list(list(int)), int, int)
        """

        try:
            A = VecEnc._check_vectors(A)
        except TypeError:
            # e.g. a plain list of literals, whose rows are not iterable
            raise ValueError('Not a matrix: expected a list of rows')

        if not A or not A[0]:
            raise ValueError('A matrix must have at least one row and one '
                             'column')

        n, m = len(A), len(A[0])

        if any(len(row) != m for row in A):
            raise ValueError('All rows of a matrix must have the same length')

        return A, n, m
