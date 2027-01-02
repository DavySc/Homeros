using System;
using System.Threading;
using System.Threading.Tasks;
static class P {
    static volatile int x;
    static void Spin() {
        while (true) {
            x += 1;
        }
    }
    static void Sleep() {
        while (true) {
            Thread.Sleep(20);
        }
    }
    static void Wait() {
        new ManualResetEvent(false).WaitOne();
    }
    static void Tasks() {
        var t = new Task[4];
        for (int i = 0; i < 4; i++) t[i] = Task.Run(Spin);
        Task.WaitAll(t);
    }
    static async Task Delays() {
        while (true) {
            await Task.Delay(5);
            x += 1;
        }
    }
    static void Fw() {
        var a = new int[2000000];
        var r = new Random(1);
        while (true) {
            for (int i = 0; i < a.Length; i++) a[i] = r.Next();
            Array.Sort(a);
        }
    }
    static void Alloc() {
        while (true) {
            var s = new byte[1 << 16];
            x += s.Length;
        }
    }
    static void Many() {
        for (int i = 0; i < 100; i++) new Thread(Sleep).Start();
        Spin();
    }
    static void Bp() {
        while (true) {
            x += 1;
            Thread.Sleep(1);
        }
    }
    static int Long() {
        int s = 0;
        for (long i = 0; i < 20000000000; i++) s += (int)i;
        return s;
    }
    static void Step() {
        int a = 1;
        int b = Long();
        Console.WriteLine(a + b);
    }
    static int Main(string[] a) {
        Console.WriteLine("mode " + a[0]);
        switch (a[0]) {
            case "spin": Spin(); break;
            case "sleep": Sleep(); break;
            case "wait": Wait(); break;
            case "tasks": Tasks(); break;
            case "delays": Delays().GetAwaiter().GetResult(); break;
            case "fw": Fw(); break;
            case "alloc": Alloc(); break;
            case "many": Many(); break;
            case "bp": Bp(); break;
            case "step": Step(); break;
            case "exit": Thread.Sleep(int.Parse(a[1])); return 3;
        }
        return 0;
    }
}
