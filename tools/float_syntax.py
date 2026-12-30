"""Read a C's expressions into Nodes, and its line markers: what the float
pass (tools/floats.py) reads beyond tools/csource.py's tokens and Walks.
"""

from csource import TYPE_WORDS

GNU_TYPES = {'typeof', '__typeof', '__typeof__', '__typeof_unqual', '__typeof_unqual__', '_Atomic', '_Complex',
             '__complex', '__complex__', '__attribute', '__attribute__', '__const__', 'restrict', '__restrict',
             '__restrict__', '_Float32', '_Float64', '_Float32x'}
# the operators that give a type's size or alignment, whose operand GCC
# doesn't evaluate but for a variable-length array's sizeof
SIZES = ('sizeof', '_Alignof', '__alignof__', '__alignof')
# the assignment operators, which conditional() takes as no operator
ASSIGNMENTS = {'=', '*=', '/=', '%=', '+=', '-=', '<<=', '>>=', '&=', '^=', '|='}
# C's binary operators by precedence, the highest first
BINARY = {operator: 10 - rank for rank, operators in enumerate(
    (('*', '/', '%'), ('+', '-'), ('<<', '>>'), ('<', '>', '<=', '>='), ('==', '!='), ('&',), ('^',), ('|',),
     ('&&',), ('||',))) for operator in operators}
# the kinds of token a primary node is, none of which an expression comes
# before
PRIMARY = ('number', 'name', 'string', 'character')


def markers(directives):
    """Each line marker among directives, as C gives its markers."""
    return [(each.line, each.words[0].text[1:-1], int(each.name), tuple(int(word.text) for word in each.words[1:]))
            for each in directives if each.name.isdigit() and each.words and each.words[0].text[0] == '"'
            and all(word.kind == 'number' and word.text.isdigit() for word in each.words[1:])]


class Node:
    """A node of an expression: its kind, its operator, or else its text; the
    indexes of its first token and of the one past its last; its operands;
    and for a cast or a type name, what its reader's term() gives of the
    type name."""

    __slots__ = ('kind', 'what', 'start', 'end', 'operands', 'term')

    def __init__(self, kind, what, start, end, operands=(), term=None):
        self.kind, self.what, self.start, self.end, self.operands, self.term = kind, what, start, end, operands, term


class Expressions:
    """The tokens of a Tokens from start to end, read into Nodes by C's
    grammar, each Node indexing the tokens. conditional() reads an
    expression to the first assignment or comma outside its brackets, as
    postfix() reads each of a call's arguments and a subscript, assignment()
    one to its first comma there, as an initializer is, full() a whole one,
    its assignments and commas among it, as the middle operand of a ?: is,
    and read() a conditional one to end, which an opaque node holds with
    what lies past it where anything does.

    A primary node is a number, a name, a string or a character constant. C
    joins a run of strings into one, so a run is one string node, whose text
    is theirs, a space apart. A cast, a unary or binary operator, a
    conditional, an assignment, a comma and parentheses take their operands;
    and the rest, an opaque node, takes each expression it reads, but a
    sizeof's or an _Alignof's, and where it reads no further, the numbers
    and type names after them, as atoms() gives them. It takes whole the
    brackets of a call, a subscript and a compound literal, and parentheses
    that hold no one expression. It takes parentheses as a cast's where
    their first word opens a type name, one of TYPE_WORDS or GNU_TYPES, or
    names a typedef where it stands, or where a name, a constant, a string
    or a { follows them.

    A subclass says what a name and a type name are: typedef_at(name, at)
    whether name names a typedef at the token at; typename(text, at)
    whether that word is a type name an opaque node takes; and term(words)
    what a cast's or a type name's node holds of the type name whose texts
    words are."""

    # what an opaque node says of C past the expression read() reads, and of
    # a postfix operator but a call's and a subscript's
    unread, untaken = 'C past the expression', 'an operator the reader doesn\'t take'

    def __init__(self, tokens, start=0, end=None):
        self.tokens, self.at, self.end = tokens, start, len(tokens) if end is None else end

    def within(self, start, end):
        """A reader of the same kind, of the tokens from start to end."""
        reader = object.__new__(type(self))
        reader.__dict__.update(self.__dict__)
        reader.at, reader.end = start, end
        return reader

    def text(self):
        return self.tokens[self.at].text if self.at < self.end else None

    def read(self):
        start, node = self.at, self.conditional()
        if self.at < self.end:
            return Node('opaque', self.unread, start, self.end, [node] + self.atoms(self.at, self.end))
        return node

    def full(self):
        """A full expression, with its assignments and commas."""
        start, node = self.at, self.assignment()
        while self.text() == ',':
            self.at += 1
            right = self.assignment()
            node = Node('comma', ',', start, self.at, [node, right])
        return node

    def assignment(self):
        start, node = self.at, self.conditional()
        if self.text() in ASSIGNMENTS:
            operator = self.text()
            self.at += 1
            right = self.assignment()
            node = Node('assign', operator, start, self.at, [node, right])
        return node

    def atoms(self, start, end):
        """The numbers among the tokens from start to end, and the type names
        typename() gives, as Nodes, which an opaque node takes as its
        operands."""
        found = []
        for index, token in enumerate(self.tokens[start:end], start):
            if token.kind == 'number':
                found.append(Node('number', token.text, index, index + 1))
            elif self.typename(token.text, index):
                found.append(Node('type', token.text, index, index + 1, term=self.term([token.text])))
        return found

    def conditional(self):
        start, node = self.at, self.binary(1)
        if self.text() != '?':
            return node
        self.at += 1
        then = self.full()
        if self.text() != ':':
            return Node('opaque', '?', start, self.at, [node, then])
        self.at += 1
        otherwise = self.conditional()
        return Node('conditional', '?', start, self.at, [node, then, otherwise])

    def binary(self, level):
        start, node = self.at, self.unary()
        while self.text() in BINARY and BINARY[self.text()] >= level:
            operator = self.text()
            self.at += 1
            right = self.binary(BINARY[operator] + 1)
            node = Node('binary', operator, start, self.at, [node, right])
        return node

    def cast(self):
        """What term() gives of the type name in the parentheses at the
        token, and the index of their closing one; or None where they hold
        an expression."""
        tokens = self.tokens
        first = tokens[self.at + 1] if self.at + 1 < self.end else None
        if first is None or first.kind != 'name':
            return None
        close = tokens.closing(self.at)
        after = tokens[close + 1] if close + 1 < self.end else None
        if not (first.text in TYPE_WORDS or first.text in GNU_TYPES or self.typedef_at(first.text, self.at + 1) or
                after is not None and (after.kind in PRIMARY or after.text == '{')):
            return None
        return self.term([token.text for token in tokens[self.at + 1:close]]), close

    def unary(self):
        start, text = self.at, self.text()
        cast = self.cast() if text == '(' else None
        if cast:
            type, close = cast
            self.at = close + 1
            if self.text() == '{':
                end = self.tokens.closing(self.at)
                operands = self.atoms(self.at, end)
                self.at = end + 1
                return self.postfix(Node('opaque', 'a compound literal', start, self.at, operands))
            operand = self.unary()
            return Node('cast', ' '.join(token.text for token in self.tokens[start + 1:close]), start, self.at,
                        [operand], type)
        if text in SIZES:
            # a type name in parentheses, or else a unary expression, a compound literal among them
            self.at += 1
            cast = self.cast() if self.text() == '(' else None
            if cast and not (cast[1] + 1 < self.end and self.tokens[cast[1] + 1].text == '{'):
                self.at = cast[1] + 1
            else:
                self.unary()
            return Node('opaque', text, start, self.at)
        if text in ('-', '+', '!', '~', '&', '*', '++', '--'):
            self.at += 1
            operand = self.unary()
            return Node('unary', text, start, self.at, [operand])
        return self.postfix(self.primary())

    def primary(self):
        start = self.at
        if start >= self.end:
            return Node('opaque', 'nothing', start, start)
        token = self.tokens[start]
        self.at += 1
        if token.text == '(':
            inner = self.conditional()
            if self.text() == ')':
                self.at += 1
                return Node('parentheses', '(', start, self.at, [inner])
            end = self.tokens.closing(start)
            operands = [inner] + self.atoms(self.at, end)
            self.at = end + 1
            return Node('opaque', '(', start, self.at, operands)
        while token.kind == 'string' and self.at < self.end and self.tokens[self.at].kind == 'string':
            self.at += 1
        if token.kind in PRIMARY:
            return Node(token.kind, ' '.join(each.text for each in self.tokens[start:self.at]), start, self.at)
        return Node('opaque', token.text, start, self.at)

    def postfix(self, node):
        while self.text() in ('(', '[', '.', '->', '++', '--'):
            text, start = self.text(), self.at
            if text in ('(', '['):
                self.at = self.tokens.closing(start) + 1
            else:
                self.at += 1 if text in ('++', '--') else 2
            inner = self.within(start + 1, self.at - 1) if text in ('(', '[') else None
            operands = [node]
            while inner and inner.at < inner.end:
                operands.append(inner.conditional())
                inner.at += 1
            what = {'(': 'a call', '[': 'a subscript'}.get(text, f'{text}, {self.untaken}')
            node = Node('opaque', what, node.start, self.at, operands)
        return node
