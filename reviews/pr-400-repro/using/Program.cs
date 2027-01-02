using System;
class D : IDisposable {
    public static int n;
    public void Dispose() {
        n += 1;
    }
}
static class P {
    static void Main() {
        Console.WriteLine("start");
        using (var d = new D()) {
            D.n += 2;
        }
        foreach (var x in new System.Collections.Generic.List<int> { 1 })
            D.n += x;
        Console.WriteLine(D.n);
    }
}
