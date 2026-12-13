"""Specialize the original Very-Fast graph for AITracker's single-image input."""
from pathlib import Path
import sys
import onnx
from onnx import helper, TensorProto

def prepare(source, target):
    model = onnx.load(source)
    graph = model.graph
    nodes = {node.name: node for node in graph.node}
    squeeze = nodes["Squeeze_49"]
    if (model.opset_import[0].version != 10 or squeeze.op_type != "Squeeze"
            or squeeze.input[0] != nodes["Gemm_48"].output[0]
            or squeeze.output[0] != nodes["MatMul_50"].input[0]):
        raise ValueError("Unexpected Very-Fast export")
    # Gemm returns [1,512]. With a symbolic batch size, implicit Squeeze
    # can infer a scalar in ORT 1.20. Remove only the singleton batch axis.
    graph.input[0].type.tensor_type.shape.dim[0].dim_value = 1
    del squeeze.attribute[:]
    squeeze.attribute.append(helper.make_attribute("axes", [0]))
    graph.output[0].CopyFrom(helper.make_tensor_value_info("output", TensorProto.FLOAT, [136]))
    onnx.checker.check_model(model, full_check=True)
    onnx.save(model, target)

if __name__ == "__main__":
    prepare(Path(sys.argv[1]), Path(sys.argv[2]))
