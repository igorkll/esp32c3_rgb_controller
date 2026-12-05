$fn = 100;

diameter = 130;
height = 40;
border_size = 4;

spindle_diameter = 10;

change_board_size_x = 18;
change_board_size_y = 4;
change_board_offset_y = 1;

module speaker_grid(side, depth,
                    spacing    = 2.5,
                    max_r      = 1,
                    edge_ratio = 0.5,
                    margin     = 1) {

    R  = min(side, side)/2 - margin - max_r;
    nx = ceil((side/2) / spacing);
    ny = ceil((side/2) / spacing);

    for (i = [-nx : nx], j = [-ny : ny]) {
        x = i * spacing;
        y = j * spacing;
        d = sqrt(x*x + y*y);
        if (d <= R) {
            r = max_r * (1 - (1 - edge_ratio) * pow(d / R, 2));
            translate([x, y, -depth/2])
                cylinder(h = depth, r = r, $fn = 24);
        }
    }
}

// Центральное отверстие
difference() {
    cylinder(h = height, d = diameter);

    // Внутренняя полость
    translate([0, 0, border_size])
        cylinder(
            h = height + 1,
            d = diameter - border_size * 2
        );

    // Отверстие под шпиндель
    translate([0, 0, -1])
        cylinder(
            h = border_size + 2,
            d = spindle_diameter
        );
    
    translate([(diameter / 2) - (border_size / 2), 0, border_size + (change_board_size_y / 2) + change_board_offset_y])
        cube([border_size * 2, change_board_size_x, change_board_size_y], center = true);
}
