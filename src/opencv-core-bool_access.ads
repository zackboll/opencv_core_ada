with OpenCV.Core.Channel_Access;

--  CV_Bool channels. False is stored as byte 0 and True as 1. A read of
--  any other byte raises OpenCV_Error before constructing an Ada Boolean.

package OpenCV.Core.Bool_Access is new
  OpenCV.Core.Channel_Access (Boolean, Bool);
