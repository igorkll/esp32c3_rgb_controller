$fn = 100;

diameter = 130;
height = 40;
border_size = 4;

spindle_diameter = 10;

change_board_size_x = 18;
change_board_size_y = 4;
change_board_offset_y = 1;

speakergrid_size = 30;
speakergrid_height = border_size + 1;
speakergrid_offset_x = -diameter * 0.27;
speakergrid_offset_y = 0;
speakergrid_offset_z = border_size / 2;

switch_width = 14.5;
switch_height = 8.5;
switch_offset_y = change_board_offset_y + change_board_size_y + 4;

screw_d = 2.4;
screw_h = 20;
screw_count = 6;
screw_offset = 8;
screw_radius = (diameter / 2) - (border_size / 2);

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
    
    translate([speakergrid_offset_x, speakergrid_offset_y, speakergrid_offset_z])
        speaker_grid(speakergrid_size, speakergrid_height);
        
    translate([(diameter / 2) - (border_size / 2), 0, border_size + (switch_height / 2) + switch_offset_y])
        cube([border_size * 2, switch_width, switch_height], center = true);
       
    for (i = [0 : screw_count - 1]) {
        rotate([0, 0, i * 360 / screw_count])
            translate([screw_radius, 0, height - screw_h])
                cylinder(
                    h = screw_h + 1,
                    d = screw_d
                );
    }
}
