using Xunit;
namespace Shop.Tests
{
    public class CartTests
    {
        [Fact]
        public void Adds()
        {
            string s = "x";
            Assert.Equal(1, s.Length);
        }

        [Theory]
        [InlineData(2)]
        [InlineData(3)]
        public void Twice(int n) { Assert.Equal(n, n); }

        public class Nested
        {
            [Fact] public void Inner() { }
        }
    }
    public class CartTestsMore
    {
        [Fact] public void Other() { }
    }
    public class Gen<T>
    {
        [Fact] public void InGeneric() { }
    }
    public class GenInt : Gen<int> { }
    public class Überprüfung
    {
        [Fact] public void Prüft() { }
    }
}
namespace Other.Shop.Tests
{
    public class CartTests
    {
        [Fact] public void Adds() { }
    }
}
