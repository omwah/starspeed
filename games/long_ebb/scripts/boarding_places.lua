-- The places of the boarding walk's rooms, in their own measures. Written by tools/boarding_sheets.py.
--   walk    where the pilot goes, one place after another, on the way out
--   ride    how far the hoist goes in the picture, across and up
--   stands  how far up the pilot stands on it
--   porter  where the porter fetches a part from, and where it sets it down
return {
  tug_bridge = {
    walk = { { 1109, 728 }, { 584, 734 }, { 390, 734 } },
    ride = { 38, -599 },
    stands = 10,
  },
  tug_lock = {
    walk = { { 1583, 967 }, { 1110, 871 }, { 626, 777 }, { 637, 740 }, { 698, 541 } },
    ride = { 76, 1052 },
    stands = 12,
  },
  ark_lock = {
    walk = { { 960, 456 }, { 960, 662 }, { 608, 728 }, { 151, 701 }, { 229, 603 } },
    porter = { { 1264, 752 }, { 1611, 722 } },
  },
}
