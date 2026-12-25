// The oracle for homeros-clr's Portable PDB reader: System.Reflection.Metadata's
// view of each .pdb named, one line per fact, as test_debug_ppdb prints its own.
// Recording (from tests/): dotnet run --project ppdb_oracle -- test_debug_ppdb/*.pdb > test_debug_ppdb.txt
using System.Reflection.Metadata;
using System.Reflection.Metadata.Ecma335;
foreach (var f in args) {
    Console.WriteLine($"file {f}");
    try {
        using var s = File.OpenRead(f);
        using var p = MetadataReaderProvider.FromPortablePdbStream(s);
        var r = p.GetMetadataReader();
        foreach (var h in r.Documents)
            Console.WriteLine($"doc {MetadataTokens.GetRowNumber(h)} {r.GetString(r.GetDocument(h).Name)}");
        foreach (var h in r.MethodDebugInformation) {
            var m = r.GetMethodDebugInformation(h);
            if (m.SequencePointsBlob.IsNil) continue;
            foreach (var q in m.GetSequencePoints())
                Console.WriteLine($"sp {MetadataTokens.GetRowNumber(h)} {q.Offset} {MetadataTokens.GetRowNumber(q.Document)} {q.StartLine} {q.StartColumn} {q.EndLine} {q.EndColumn}");
        }
    } catch (Exception) { Console.WriteLine("not a pdb"); }
}
