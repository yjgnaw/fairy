use bullet_lib::{
    game::formats::chess_board::ChessBoard,
    trainer::{
        schedule::{lr, wdl, TrainingSchedule, TrainingSteps},
        settings::LocalSettings,
    },
    value::{loader, ValueTrainerBuilder},
};

// NOTE:
// This is a minimal template intended to be edited for your own dataset and architecture.
// It targets value-network style training, which is Bullet's strongest path.

const HIDDEN: usize = 128;
const SCALE: i32 = 400;

fn main() {
    let trainer = ValueTrainerBuilder::<ChessBoard>::default()
        .quantisations(&[255, 64])
        .single_perspective()
        .optimiser(bullet_lib::nn::optimiser::AdamW)
        .input("stm", bullet_lib::inputs::Chess768)
        .output_buckets(1)
        .feature_transformer(HIDDEN)
        .add_layer(1)
        .activate(bullet_lib::nn::Activation::SCReLU)
        .loss_fn(|output, target| output.sigmoid().squared_error(target))
        .build(|builder, stm_inputs, ntm_inputs| {
            let l0 = builder.new_affine("l0", 768, HIDDEN);
            let l1 = builder.new_affine("l1", 2 * HIDDEN, 1);

            let stm_hidden = l0.forward(stm_inputs).screlu();
            let ntm_hidden = l0.forward(ntm_inputs).screlu();
            let hidden = stm_hidden.concat(ntm_hidden);
            l1.forward(hidden)
        });

    let schedule = TrainingSchedule {
        net_id: "fairy_bullet_value".to_string(),
        eval_scale: SCALE as f32,
        steps: TrainingSteps {
            batch_size: 16_384,
            batches_per_superbatch: 6_104,
            start_superbatch: 1,
            end_superbatch: 200,
        },
        wdl_scheduler: wdl::ConstantWDL { value: 0.75 },
        lr_scheduler: lr::ExponentialDecayLR {
            initial_lr: 0.001,
            final_lr: 0.0001,
            final_superbatch: 200,
        },
        save_rate: 10,
    };

    let settings = LocalSettings {
        threads: 2,
        test_set: None,
        output_directory: "./checkpoints",
        batch_queue_size: 64,
    };

    // Bullet text converted to internal format should be loaded via DirectSequentialDataLoader
    // after conversion with bullet-utils. Adjust path to your prepared training file.
    let data_loader = loader::DirectSequentialDataLoader::new(&["../data/baseline.data"]);

    trainer.run(&schedule, &settings, &data_loader);
}
