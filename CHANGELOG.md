# Changelog

## vertexc 1.3 / Vertex IDE 1.8 / Documentation 2.1

### Language
- **Inheritance**: `Class(TBase)` / `Class Extends TBase`; derived classes inherit fields, methods and (when they declare none) constructors.
- **Virtual methods**: `Virtual`, `Override`, `Abstract` (prefix or suffix style); virtual destructors added automatically.
- **Visibility is enforced**: `Public`, `Protected`, `Private`.
- **Properties**: `Property Name: T read X write Y;` backed by a field or by methods; read-only supported.
- `Inherited Create(args)` / `Inherited Method(args)`, `Self`, field default values, `a, b: Integer;`, `x: Integer = 5;`.
- **Units**: `Unit Name;` puts a library in its own namespace; qualified names such as `Math.Sqrt(x)`.
  `console.vtx`, `math.vtx` and `vcl.vtx` are treated as the units `Console`, `Math` and `VCL` automatically (the files themselves are unchanged), so their names no longer clash.
- Each import is expanded once; imports are also searched next to the main source and next to `vertexc`.

### Fixes
- `With` no longer needs a doubled semicolon and now opens a real member scope.
- Array type aliases (`Type TNums = Array[1..3] Of Integer;`) compile; arrays with constant or non-zero lower bounds are sized correctly.
- `Absolute` now means what it says: overlay another variable, or map to a fixed address.
- `Input(v)` converts to the type of `v` (Integer, Real, Boolean, Char, String).
- `/` is real division (`7 / 2 = 3.5`, use `Div` for integers); `And` / `Or` are logical (short-circuit) when an operand is a comparison, `Not` or a Boolean literal, bitwise otherwise.
- Reading an upper-case field of an object (`p^.Name`) no longer emits a method call.

### Form Designer fix
- Components dragged onto an existing form now appear in the running program: `ApplyVForm` creates every control that is in the `.vform` but not in the code, and the new `FindControl("Name")` returns its handle so you can attach events.
- The IDE copies the `.vform` next to the built EXE on every compile (before, an EXE built into a different folder loaded a stale layout).
- `vcl.vtx` changed only by these additions; it still works with older compilers.

- Several constants can share one `Const` keyword (`Const A = 1; B = 2;`).
- New example: `GUI_Fractal_Explorer` (interactive Mandelbrot / Julia viewer on the canvas).

### Tooling
- Error messages show the source line, a caret, and hints (missing `;` reported on the right line, lowercase keywords, `:=`, `=` used as assignment).
- `vertex_build.py` now parses the compiler's `Error in FILE at line N` messages.
- IDE: new flat, themed interface (Dark, Light, Monokai, Nord), new keywords highlighted.
- New examples: `Console_OOP_Inheritance`, `Console_Input_Types`, `Console_Units`.
