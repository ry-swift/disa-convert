declare module 'sexpr-plus' {
  namespace sexprPlus {
    interface Position {
      readonly offset: number;
      readonly line: number;
      readonly column: number;
    }

    interface Location {
      readonly start: Position;
      readonly end: Position;
    }

    interface AtomNode {
      readonly type: 'atom' | 'string';
      readonly content: string;
      readonly location: Location;
    }

    interface ListNode {
      readonly type: 'list';
      readonly content: readonly Node[];
      readonly location: Location;
    }

    type Node = AtomNode | ListNode;

    interface ParseError extends Error {
      readonly location?: Location;
    }
  }

  const sexprPlus: {
    readonly SyntaxError: new (...args: readonly unknown[]) => sexprPlus.ParseError;
    parse(input: string, options?: { readonly startRule?: string }): sexprPlus.Node[];
  };

  export = sexprPlus;
}
