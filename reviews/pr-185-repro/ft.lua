for _, n in ipairs({"a.vh","a.C","a.H","a.v","a.CPP","a.Cpp","a.HPP","a.c","a.h","a.tpp","a.txx","a.hxx","a.h++","a.hh","a.inc","a.cu","a.cuh"}) do
  print(n, vim.filetype.match({filename=n}) or "-")
end
