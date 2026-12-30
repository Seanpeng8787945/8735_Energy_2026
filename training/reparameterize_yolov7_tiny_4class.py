"""Re-parameterize a 4-class YOLOv7-tiny checkpoint for deployment."""
from copy import deepcopy
import argparse
import torch
import yaml
from models.yolo import Model
from utils.torch_utils import select_device, is_parallel

ap = argparse.ArgumentParser()
ap.add_argument('--weights', required=True)
ap.add_argument('--deploy-yaml', required=True)
ap.add_argument('--output', required=True)
args = ap.parse_args()

device = select_device('0', batch_size=1)
ckpt = torch.load(args.weights, map_location=device, weights_only=False)
names = list(ckpt['model'].names)
nc = len(names)
model = Model(args.deploy_yaml, ch=3, nc=nc).to(device)
with open(args.deploy_yaml, encoding='utf-8') as f:
    yml = yaml.safe_load(f)
anchors = len(yml['anchors'][0]) // 2
state = ckpt['model'].float().state_dict()
intersect = {k: v for k, v in state.items() if k in model.state_dict() and v.shape == model.state_dict()[k].shape}
model.load_state_dict(intersect, strict=False)
model.names = names
model.nc = nc
head = model.state_dict()
for i in range((nc + 5) * anchors):
    head['model.77.m.0.weight'][i] *= state['model.77.im.0.implicit'].data[:, i, : :].squeeze()
    head['model.77.m.1.weight'][i] *= state['model.77.im.1.implicit'].data[:, i, : :].squeeze()
    head['model.77.m.2.weight'][i] *= state['model.77.im.2.implicit'].data[:, i, : :].squeeze()
for j in range(3):
    head[f'model.77.m.{j}.bias'].data += state[f'model.77.m.{j}.weight'].mul(state[f'model.77.ia.{j}.implicit']).sum(1).squeeze()
    head[f'model.77.m.{j}.bias'].data *= state[f'model.77.im.{j}.implicit'].data.squeeze()
out = {'model': deepcopy(model.module if is_parallel(model) else model).half(), 'optimizer': None, 'training_results': None, 'epoch': -1}
torch.save(out, args.output)
print(f'Saved {args.output} ({nc} classes: {names})')
