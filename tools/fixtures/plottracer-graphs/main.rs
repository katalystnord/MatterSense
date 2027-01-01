// Writes tests/fixtures/plottracer/several-graphs.json with PlotTracer's own
// JSON exporter (github.com/katalystnord/plottracer, branch v3.8, 258bb58):
// two stress-strain graphs of one figure, each with a curve named "steel",
// and between them a graph that is no curve. The numbers are made up.
//
// A package of its own beside a PlotTracer checkout, with path dependencies
// on plottracer-engine and plottracer-core:
//   cargo run --ignore-rust-version > several-graphs.json
use plottracer_core::model::export_values::ExportValue::{Null, Num};
use plottracer_engine::csv_export::{build_series_json, ExportRow, SeriesForCsv};

fn curve(name: &str, points: &[(f64, Option<f64>)]) -> SeriesForCsv {
    let row = |&(x, y): &(f64, Option<f64>)| ExportRow {
        px: 0.0,
        py: 0.0,
        values: vec![Num(x), y.map_or(Null, Num)],
        role: None,
        supplied: None,
    };
    SeriesForCsv { name: name.into(), rows: points.iter().map(row).collect(), ..Default::default() }
}

fn main() {
    let fields = ["X".to_string(), "Y".to_string()];
    let room = [
        curve("steel", &[(0.0, Some(0.0)), (0.2, Some(400.0)), (5.0, Some(520.0)), (12.0, Some(560.0))]),
        curve("copper", &[(0.0, Some(0.0)), (0.1, Some(70.0)), (20.0, None), (30.0, Some(220.0))]),
    ];
    let hot = [curve("steel", &[(0.0, Some(0.0)), (0.2, Some(250.0)), (8.0, Some(310.0))])];
    let graph = |n: &str, kind: &str, data: String| (n.to_string(), kind.to_string(), data);
    print!("{}", plottracer_engine::graphs::graphs_json(&[
        graph("Room temperature", "xy", build_series_json(&room, &fields, &[])),
        graph("Grain map", "heatmap", "{\"cells\": []}".into()),
        graph("600 C", "xy", build_series_json(&hot, &fields, &[])),
    ]));
}
