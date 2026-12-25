with Demo.Kernels;
with Demo.Lengths;

--  Library-level instance of the generic kernels.
package Demo.Instances is new
  Demo.Kernels
    (Real    => Float,
     Lengths => Demo.Lengths,
     Boxed   => Demo.Lengths);
