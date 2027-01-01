import NautyVerified.Source.Link

/-! # u16.c and the program that calls it, as Lean terms

`c/csyntax/*.json` is what CompCert's own C front end made of `src/lsp/u16.c` (
unchanged) and `c/main.c`; `c_unit` reads them, `c_link` links
them, and the kernel checks each step after that. -/

namespace NautyVerified.Source

c_unit u16 from "c/csyntax/u16.json"
c_unit main from "c/csyntax/main.json"
c_link prog := main u16

end NautyVerified.Source
