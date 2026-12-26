// Fit dummy for the split-flap chain end module (V1).
// Print it and check the room at the chain end before ordering boards.
// Part heights are typical values; measure your own parts.
board = [41.0, 30.0, 1.6];
show_parts = true;
// A plain 35 x 35 mm stand-in for the last v5.1 board, placed as if this
// module were plugged onto it (face A, the end with pins). It shows how far
// the module reaches past the chain. Set to false to print the module alone.
show_neighbor = true;
gap = 1.0;  // between the two boards when plugged together; measure yours

difference() {
    cube(board);
    translate([5.50, 25.50, -1]) cylinder(d=3.20, h=5, $fn=32);
    translate([37.50, 3.50, -1]) cylinder(d=3.20, h=5, $fn=32);
}
if (show_parts) {
    // right-angle socket at the mating edge
    color("dimgray") translate([0, 4.70, board[2]]) cube([8.45, 10.2, 2.6]);
    // capacitor, upright
    color("navy") translate([29, 13.58, board[2]]) cylinder(d=10, h=13, $fn=48);
    // screw terminal
    color("green") translate([29.38, 21.95, board[2]]) cube([10.2, 7.65, 10]);
    // resettable fuse, 2.5 A hold: 12.0 x 18.3 x 3.0 mm at most (Bourns MF-R250)
    color("orange") translate([35.5, 7.62, board[2]]) cube([3, 12.0, 18.3]);
}
if (show_neighbor) {
    // v5.1: GND row 20.75 mm below its top edge; this module: 16.38 mm.
    color("gray") translate([-gap - 35, -0.63, 0]) cube([35, 35, 1.6]);
    color("gray") translate([-gap - 0.01, 4.70, 0]) cube([gap + 0.02, 8, 0.6]);  // joins the two for printing
}
