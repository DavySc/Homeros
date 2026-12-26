using Xunit;
namespace A.B {
 namespace C {
  public record R {
    public R() { }
    public int P { get; set; }
    [Fact] public void T1() { }

    [Fact]
    public void T2() {
       void Local() { }
       Local();
    }
    public interface I { public class Deep { [Fact] public void T3() { } } }
  }
 }
}
