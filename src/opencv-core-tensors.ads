--  Native OpenCV transformations of N-dimensional Mats: axis permutation
--  (cv::transposeND), reversal along one axis (cv::flipND) and expansion to a
--  larger shape (cv::broadcast).
--
--  Axis numbering. Axes are numbered from 1, as in OpenCV.Core.Extent and
--  OpenCV.Core.Shape: axis 1 is the first (slowest varying) dimension, so a
--  two-dimensional Mat has rows on axis 1 and columns on axis 2. Element
--  indices stay zero-based.
--
--  Array parameters. Permutations and shapes are read in iteration order.
--  Their index bounds are not significant.
--
--  Results. Every operation returns a new continuous Mat with its own
--  storage and the depth and channel count of its source. It never shares
--  storage with the source, even when no element moves.
--
--  Availability. The operations first shipped in different OpenCV releases,
--  and Is_Available reports what the binding was built with. An unavailable
--  operation raises OpenCV_Error; no substitute algorithm is used.
--
--  Worked example, for an OpenCV release that provides all three operations:
--
--     declare
--        use OpenCV.Core;
--        use OpenCV.Core.Tensors;
--        --  Two images of 4 rows by 5 columns, with 3 planes each.
--        Batch   : constant Mat :=
--          Create (Shape => (2, 3, 4, 5), Element_Type => (Float32, 1));
--        --  Planes last: the shape is (2, 4, 5, 3).
--        Last    : constant Mat := Transpose_ND (Batch, (1, 3, 4, 2));
--        --  Each image mirrored left to right.
--        Mirror  : constant Mat := Flip_ND (Batch, Axis => 4);
--        --  One offset per plane, repeated over every image and position.
--        Offsets : constant Mat :=
--          Create (Shape => (3, 1, 1), Element_Type => (Float32, 1));
--        Full    : constant Mat := Broadcast (Offsets, (2, 3, 4, 5));
--     begin
--        null;
--     end;

package OpenCV.Core.Tensors is

   --  Largest number of dimensions any supported OpenCV release can store.
   --  OpenCV 5 stores at most 10.
   Maximum_Rank : constant := 32;

   --  Number of one Mat dimension, counted from 1.
   type Axis_Number is range 1 .. Maximum_Rank;

   --  A reordering of the axes of a Mat. The element at position I names the
   --  source axis that becomes axis I of the result, so (2, 1) exchanges rows
   --  and columns. A valid permutation of an N-dimensional Mat holds each of
   --  1 .. N exactly once.
   type Axis_Permutation is array (Positive range <>) of Axis_Number;

   --  Version-dependent native feature.
   --  @enum Transposition Transpose_ND for continuous single-channel Mats.
   --  Present from OpenCV 4.6.
   --  @enum General_Transposition Transpose_ND for multi-channel Mats and
   --  non-continuous views as well. Present from OpenCV 5.1.
   --  @enum Axis_Reversal Flip_ND. Present from OpenCV 4.7.
   --  @enum Broadcasting Broadcast. Present from OpenCV 4.9.
   type Capability is
     (Transposition, General_Transposition, Axis_Reversal, Broadcasting);

   --  Reports whether the OpenCV release the binding was built with provides
   --  a feature. This query is callable on every supported release.
   --  @param Feature The feature to look up.
   --  @return True when the feature can be used.
   function Is_Available (Feature : Capability) return Boolean;

   --  Reorders the axes of Self. Axis I of the result is axis Permutation (I)
   --  of Self, counting positions from the start of Permutation. The channels
   --  of an element stay together. Unlike OpenCV.Core.Transpose, any rank is
   --  accepted. Unless General_Transposition is available, Self must have one
   --  channel and be continuous; Clone makes a continuous copy of a view.
   --  @param Self The nonempty Mat to reorder.
   --  @param Permutation Each axis of Self exactly once.
   --  @return A new Mat with independent storage.
   --  @exception OpenCV_Error Raised when the operation is unavailable, Self
   --  is empty or has an unsupported layout, Permutation is not a permutation
   --  of the axes of Self, or OpenCV reports a failure.
   function Transpose_ND
     (Self : Mat; Permutation : Axis_Permutation) return Mat;

   --  Reverses the order of the elements of Self along one axis. All depths,
   --  channel counts and non-continuous views are accepted. An axis of
   --  extent 1 gives an unchanged copy.
   --  @param Self The nonempty Mat to reverse.
   --  @param Axis The axis to reverse, at most the rank of Self.
   --  @return A new Mat with the shape of Self and independent storage.
   --  @exception OpenCV_Error Raised when the operation is unavailable, Self
   --  is empty, Axis exceeds the rank of Self, or OpenCV reports a failure.
   function Flip_ND (Self : Mat; Axis : Axis_Number) return Mat;

   --  Expands Self to the shape Target by repeating elements. Shapes are
   --  aligned at their last axis, and missing leading axes of Self count as
   --  extent 1. Each extent of Self must then equal the matching extent of
   --  Target or be 1, in which case its elements are repeated. The result is
   --  a full copy, not a view with repeated strides. Self must be continuous
   --  and have one channel. OpenCV releases before 5.0 also reject an
   --  expansion whose Target ends with an extent of 1.
   --  @param Self The nonempty Mat to expand.
   --  @param Target Positive extents, at least two and at least the rank of
   --  Self, whose product does not exceed 2**31 - 1.
   --  @return A new Mat with shape Target and independent storage.
   --  @exception OpenCV_Error Raised when the operation is unavailable, Self
   --  is empty or has an unsupported layout, Target is invalid, too large or
   --  incompatible with the shape of Self, or OpenCV reports a failure.
   function Broadcast (Self : Mat; Target : Dimension_Array) return Mat;

end OpenCV.Core.Tensors;
